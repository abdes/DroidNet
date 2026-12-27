#!/usr/bin/env python3
"""Check the links of the Vortex designs and the engine plans, and the links to them."""

from __future__ import annotations

import argparse
import json
import re
import subprocess
from collections import Counter
from pathlib import Path
from urllib.parse import unquote

ENGINE = Path(__file__).resolve().parents[2]
DESIGNS = ENGINE / "design/vortex"
PLANS = ENGINE / "plan"
REPO = ENGINE.parents[1]
# [text](target), or a definition such as [text]: target
LINK = re.compile(r"(?:\]\(|^\[[^\]\n^]+\]:\s+)([^)\n]+)\)?", re.MULTILINE)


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


def is_checked(path: Path) -> bool:
    """Tell whether a path is among the Vortex designs or the engine plans."""
    return path.is_relative_to(DESIGNS) or path.is_relative_to(PLANS)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path, help="Write the complete JSON result")
    args = parser.parse_args()
    errors: list[str] = []
    unavailable: set[str] = set()
    documents = {
        p: p.read_text(encoding="utf-8-sig")
        for folder in (DESIGNS, PLANS)
        for p in folder.rglob("*.md")
    }
    tracked = set(
        subprocess.check_output(["git", "ls-files", "-z"], cwd=REPO)
        .decode()
        .split("\0")
    )
    incoming = {}
    for name in tracked:
        path = REPO / name
        if path.suffix.lower() != ".md" or is_checked(path) or not path.is_file():
            continue
        text = without_code(path.read_text(encoding="utf-8-sig"))
        local_links = []
        for match in LINK.finditer(text):
            href = match[1]
            if re.match(r"^[a-zA-Z][\w+.-]*:", href):
                continue
            target = (path.parent / href.partition("#")[0]).resolve()
            if is_checked(target):
                local_links.append(match[0])
        if local_links:
            incoming[path] = "\n".join(local_links)
    heading_cache = {p.resolve(): headings(t) for p, t in documents.items()}
    checked_links = 0
    for path, text in (documents | incoming).items():
        label = path.relative_to(ENGINE) if is_checked(path) else path.relative_to(REPO)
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
            if fragment and target.suffix.lower() == ".md":
                if target not in heading_cache:
                    heading_cache[target] = headings(
                        target.read_text(encoding="utf-8-sig")
                    )
                if fragment not in heading_cache[target]:
                    errors.append(f"Anchor: {label} -> {href}")

    report = {
        "documents": len(documents),
        "links": checked_links,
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
