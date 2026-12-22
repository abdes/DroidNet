#!/usr/bin/env python3
"""Check the links and the milestone records of the Vortex documents."""

from __future__ import annotations

import argparse
import json
import re
import subprocess
from collections import Counter
from functools import partial
from pathlib import Path
from urllib.parse import unquote

ENGINE = Path(__file__).resolve().parents[2]
DESIGNS = ENGINE / "design/vortex"
PLANS = ENGINE / "plan/vortex"
REPO = ENGINE.parents[1]
LINK = re.compile(r"\]\(([^)\n]+)\)")


def slug(text: str) -> str:
    text = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", text)
    return re.sub(r"[^\w\- ]", "", text.lower()).replace(" ", "-")


def headings(text: str) -> set[str]:
    result: set[str] = set()
    counts: Counter[str] = Counter()
    fenced = False
    for line in text.splitlines():
        if line.startswith("```"):
            fenced = not fenced
        if fenced:
            continue
        match = re.match(r"^#+\s+(.+)", line)
        if match:
            key = slug(match[1])
            count = counts[key]
            counts[key] += 1
            result.add(key + (f"-{count}" if count else ""))
    return result


def inline_html_anchors(text: str) -> list[int]:
    """Find rendered HTML anchors, excluding fenced and inline code."""
    result = []
    fence = ""
    for number, line in enumerate(text.splitlines(), 1):
        marker = re.match(r"^\s*(`{3,}|~{3,})", line)
        if marker:
            if not fence:
                fence = marker[1]
            elif marker[1][0] == fence[0] and len(marker[1]) >= len(fence):
                fence = ""
            continue
        if not fence and re.search(r"<a\b", re.sub(r"(`+).*?\1", "", line), re.I):
            result.append(number)
    return result


def without_code(text: str) -> str:
    """Drop fenced code blocks, where brackets are code and not links."""
    kept: list[str] = []
    fence = ""
    for line in text.splitlines():
        marker = re.match(r"^\s*(`{3,}|~{3,})", line)
        if marker and not fence:
            fence = marker[1]
        elif marker and marker[1][0] == fence[0] and len(marker[1]) >= len(fence):
            fence = ""
        elif not fence:
            kept.append(line)
    return "\n".join(kept)


def normalized(text: str) -> str:
    text = LINK.sub("]", text)
    text = re.sub(r"^#+[^\n]*", "", text, flags=re.M)
    text = re.sub(r"^\|[ :|\-]+\|\s*$", "", text, flags=re.M)
    text = text.replace("**", "").replace("\\|", "|")
    return re.sub(r"\s+", "", text)


def is_milestone(path: Path) -> bool:
    """Tell whether a document is the record of a milestone."""
    return path.name == "README.md" and path.is_relative_to(PLANS)


def in_vortex(path: Path) -> bool:
    """Tell whether a path is among the designs or the plans of Vortex."""
    return path.is_relative_to(DESIGNS) or path.is_relative_to(PLANS)


def rebased_link(source: Path, match: re.Match[str]) -> str:
    """Rewrite a link of `source` as seen from the folder of the plans."""
    target, separator, anchor = match[1].partition("#")
    resolved = (source.parent / target).resolve() if target else source
    relative = resolved.relative_to(PLANS, walk_up=True).as_posix()
    return "](" + relative + ("#" + anchor if separator else "") + ")"


def status_index(documents: dict[Path, str]) -> tuple[str, list[str]]:
    """Derive the progress view from the milestone records."""
    rows = []
    errors = []
    for path, text in sorted(documents.items()):
        if not is_milestone(path):
            continue
        opening = "\n".join(text.splitlines()[:18])
        state = re.search(r"^Status: `([a-z_]+)`", opening, re.M)
        fields = {
            name: re.search(r"^\| " + name + r"\s*\| (.+?)\s*\|$", opening, re.M)
            for name in ("Outcome", "Remaining", "Evidence")
        }
        remaining_field = fields["Remaining"]
        if not state or not remaining_field or not all(fields.values()):
            errors.append(f"Missing leading status block: {path.relative_to(ENGINE)}")
            continue
        remaining = remaining_field[1]
        remaining = LINK.sub(partial(rebased_link, path), remaining)
        label = (
            "Exposure package" if path.parent.name == "exposure" else path.parent.name
        )
        rows.append(
            f"| [{label}]({path.relative_to(PLANS).as_posix()}) "
            f"| `{state[1]}` | {remaining} |"
        )
    text = (
        """# Vortex milestone status

Generated from the leading status blocks in the milestone READMEs. Edit the
owning record, then run `python tools/vortex/CheckDocumentation.py --write-status`
from the engine directory. [Open items](OPEN_ITEMS.md) owns unfinished work.

| Milestone | Status | Remaining work / scope extensions |
| --- | --- | --- |
"""
        + "\n".join(rows)
        + "\n"
    )
    return text, errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--write-status",
        action="store_true",
        help="Regenerate STATUS.md from milestone status blocks",
    )
    parser.add_argument("--report", type=Path, help="Write the complete JSON result")
    args = parser.parse_args()
    errors: list[str] = []
    unavailable: set[str] = set()
    documents = {
        p: p.read_text(encoding="utf-8-sig")
        for folder in (DESIGNS, PLANS)
        for p in folder.rglob("*.md")
        if "evidence" not in p.relative_to(folder).parts
    }
    progress, progress_errors = status_index(documents)
    errors.extend(progress_errors)
    open_work = documents.get(PLANS / "OPEN_ITEMS.md", "")
    open_rows = []
    priority = ""
    for line in open_work.splitlines():
        heading = re.match(r"^## (.+)$", line)
        if heading:
            priority = slug(heading[1])
        row = re.match(
            r"^\|\s*((?:VX-[A-Z]+-\d+|EV01-[A-Z-]+))\s*\|\s*`([a-z_]+)`\s*\|", line
        )
        if row:
            open_rows.append((priority, row[1], row[2]))
    open_ids = {row[1] for row in open_rows}
    if not open_rows or len(open_ids) != len(open_rows):
        errors.append("OPEN_ITEMS.md must contain table rows with unique work-item IDs")
    priorities = {
        "p1--current-delivery",
        "p2--engineering-follow-ups",
        "p3--unscheduled-capabilities",
    }
    for priority, item_id, state in open_rows:
        if priority not in priorities or state not in {
            "incomplete",
            "pending",
            "deferred",
            "decision",
            "verification",
        }:
            errors.append(f"Invalid open-item priority or state: {item_id}")
    for priority in priorities:
        summary = re.search(
            r"^\|\s*\[[^\]]+\]\(#"
            + re.escape(priority)
            + r"\)\s*\|[^|]+\|\s*(\d+)\s*\|",
            open_work,
            re.M,
        )
        if not summary or int(summary[1]) != sum(
            row[0] == priority for row in open_rows
        ):
            errors.append(
                f"Open-item summary count does not match its priority table: {priority}"
            )
    boundary_text = documents.get(PLANS / "ED-M08/deferred-capabilities.md", "")
    for item_id in re.findall(r"^### (EV01-[A-Z-]+)", boundary_text, re.M):
        if item_id not in open_ids:
            errors.append(f"Deferred capability missing from OPEN_ITEMS.md: {item_id}")
    progress_path = PLANS / "STATUS.md"
    if args.write_status:
        progress_path.write_text(progress, encoding="utf-8", newline="\n")
        documents[progress_path] = progress
    elif normalized(documents.get(progress_path, "")) != normalized(progress):
        errors.append("STATUS.md is stale; run CheckDocumentation.py --write-status")
    tracked = set(
        subprocess.check_output(["git", "ls-files", "-z"], cwd=REPO)
        .decode()
        .split("\0")
    )
    incoming = {}
    for name in tracked:
        path = REPO / name
        if path.suffix.lower() != ".md" or in_vortex(path) or not path.is_file():
            continue
        text = without_code(path.read_text(encoding="utf-8-sig"))
        local_links = []
        for match in LINK.finditer(text):
            href = match[1]
            if re.match(r"^[a-zA-Z][\w+.-]*:", href):
                continue
            target = (path.parent / href.partition("#")[0]).resolve()
            if in_vortex(target):
                local_links.append(match[0])
        if local_links:
            incoming[path] = "\n".join(local_links)
    heading_cache = {p.resolve(): headings(t) for p, t in documents.items()}
    graph: dict[Path, set[Path]] = {p.resolve(): set() for p in documents}
    for folder in PLANS.rglob("*"):
        if not folder.is_dir() or "evidence" in folder.relative_to(PLANS).parts:
            continue
        if folder.name in {"EX051", "EX052", "EX081", "EX082"} or re.match(
            r"^(?:EX\d+|VTX-M\d+[A-Z])_\d", folder.name
        ):
            errors.append(
                f"Use a dot-delimited subdivision folder: {folder.relative_to(PLANS)}"
            )
    checked_links = 0
    for path, text in (documents | incoming).items():
        label = path.relative_to(ENGINE) if in_vortex(path) else path.relative_to(REPO)
        if path in documents:
            for line in inline_html_anchors(text):
                errors.append(
                    f"Inline HTML anchor: {label}:{line}; use a Markdown heading"
                )
        for match in LINK.finditer(without_code(text)):
            href = unquote(match[1]).strip("<>")
            if re.match(r"^[a-zA-Z][\w+.-]*:", href) or href.startswith("//"):
                continue
            link, _, fragment = href.partition("#")
            target = (path.parent / link).resolve() if link else path.resolve()
            checked_links += 1
            if "out" in target.parts:
                if not target.exists():
                    unavailable.add(str(target))
                continue
            if not target.exists():
                errors.append(f"Link: {label} -> {href}")
                continue
            if target in graph and path.resolve() in graph:
                graph[path.resolve()].add(target)
            if fragment and target.suffix.lower() == ".md":
                if target not in heading_cache:
                    heading_cache[target] = headings(
                        target.read_text(encoding="utf-8-sig")
                    )
                if fragment not in heading_cache[target]:
                    errors.append(f"Anchor: {label} -> {href}")

    reached: set[Path] = set()
    pending = [(DESIGNS / "README.md").resolve()]
    while pending:
        path = pending.pop()
        if path in reached:
            continue
        reached.add(path)
        pending.extend(graph.get(path, set()) - reached)
    for path in documents:
        if is_milestone(path):
            if path.resolve() not in reached:
                errors.append(f"Unreachable milestone: {path.relative_to(ENGINE)}")
            if not re.search(
                r"(?:Status:|\*\*Status:\*\*)\s*`[a-z_]+`", documents[path], re.I
            ):
                errors.append(f"Missing milestone status: {path.relative_to(ENGINE)}")

    report = {
        "documents": len(documents),
        "links": checked_links,
        "open_items": len(open_rows),
        "milestone_status_records": len(re.findall(r"^\| \[", progress, re.M)),
        "unavailable_local_run_artifacts": sorted(unavailable),
        "errors": errors,
    }
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(
            json.dumps(report, indent=2) + "\n", encoding="utf-8", newline="\n"
        )
    for error in errors[:60]:
        print(error)
    print(f"{len(documents)} documents; {checked_links} links; {len(errors)} errors.")
    print(
        f"{len(unavailable)} historical local run artifacts unavailable; "
        "no runtime checks repeated."
    )
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
