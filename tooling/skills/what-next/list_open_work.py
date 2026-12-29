# pyright: strict
"""List the open work of a repository, what blocks it and what waits for it.

It reads every ROADMAP.md and the plans in the plan/ folder beside it, and
changes nothing. It knows the format of their tables and nothing about what they
say. It reports what the documents claim; whether that is true has to be checked
in the code.

Usage: python list_open_work.py [part of a project's folder]
"""

import io
import re
import subprocess
import sys
import traceback
from collections.abc import Callable, Iterable, Iterator
from dataclasses import dataclass, field
from itertools import pairwise
from pathlib import Path

FINISHED = (
    "done|validated|closed|decided|delivered|complete[d]?|superseded|"
    "retired|removed|dropped|cancelled"
)
DONE = re.compile(rf"^\W*({FINISHED})\b", re.IGNORECASE)
PARTLY = re.compile(r"\b(not|rest)\b", re.IGNORECASE)
ORDER = re.compile(
    r"\b(comes?|goe?s?|starts?|lands?|done|runs?)\b.{0,25}\b(before|after|first|last|order)\b"
    r"|order(ing)? decisions?",
    re.IGNORECASE,
)
# The names of the columns that the tables of roadmaps and plans use.
WORK = ("slice", "order", "step", "part", "milestone", "phase", "task")
NEEDS = ("needs", "depends on", "blocked by", "requires")
STATE = ("state", "status")

Row = tuple[int, list[str]]
Table = tuple[list[str], list[Row]]


@dataclass
class Item:
    """One open row of a plan, or an open milestone without readable rows."""

    key: str
    text: str
    state: str
    needs: str
    where: str
    group: str
    owner: str
    blockers: set[str] = field(default_factory=set[str])
    unread: str = ""


@dataclass
class Milestone:
    group: str
    state: str
    text: str
    where: str


@dataclass
class Roadmap:
    path: Path
    version: str = ""
    notes: list[str] = field(default_factory=list[str])
    later: list[str] = field(default_factory=list[str])
    undecided: int = 0


@dataclass
class Plan:
    group: str
    path: str
    status: str
    order: list[tuple[int, str]]
    listed: bool
    rows: int = 0


@dataclass
class Branch:
    name: str
    date: str
    lacks: int
    ahead: int


def git(*args: str) -> str:
    run = subprocess.run(
        ["git", *args], capture_output=True, text=True, encoding="utf-8", check=False
    )
    return run.stdout.rstrip("\n")


def describe(error: Exception) -> str:
    """Say in one line what went wrong, and where in this script."""
    frames = traceback.extract_tb(error.__traceback__)
    line = [f.lineno for f in frames if f.filename == __file__][-1]
    text = cut(" ".join(str(error).split()), 160)
    return f"{type(error).__name__}: {text} ({Path(__file__).name}, line {line})"


def plain(text: str) -> str:
    """Drop the Markdown of a text and keep its words."""
    text = re.sub(
        r"\[([^\]]*)\]\([^)]*\)|\[([^\]]*)\]\[[^\]]*\]",
        lambda m: m[1] or m[2] or "",
        text,
    )
    text = re.sub(r"\[([^\]]*)\]", r"\1", text)
    text = text.replace("&nbsp;", " ").replace("**", "").replace("`", "")
    return re.sub(r"\s+", " ", text).strip()


def cut(text: str, size: int) -> str:
    return text if len(text) <= size else text[: size - 1] + "…"


def split_row(line: str) -> list[str]:
    return [plain(cell) for cell in re.split(r"(?<!\\)\|", line.strip().strip("|"))]


def tables(lines: list[str]) -> Iterator[Table]:
    i = 0
    while i < len(lines) - 1:
        if not (
            lines[i].startswith("|") and re.match(r"^\|[\s:|-]+\|\s*$", lines[i + 1])
        ):
            i += 1
            continue
        rows: list[Row] = []
        j = i + 2
        while j < len(lines) and lines[j].startswith("|"):
            rows.append((j + 1, split_row(lines[j])))
            j += 1
        yield split_row(lines[i]), rows
        i = j


def column(head: list[str], names: Iterable[str]) -> int | None:
    return next((k for k, title in enumerate(head) if title.lower() in names), None)


def first_words(cells: list[str], skip: tuple[int | None, ...]) -> str:
    return next(
        (c for k, c in enumerate(cells) if k not in skip and re.search(r"\w", c)), ""
    )


def short(keys: Iterable[str]) -> str:
    by_owner: dict[str, list[str]] = {}
    for key in sorted(keys):
        owner, _, name = key.partition(" ")
        by_owner.setdefault(owner, []).append(name)
    return "; ".join(
        f"{o} {', '.join(n for n in names if n)}".strip()
        for o, names in by_owner.items()
    )


class OpenWork:
    """Everything the roadmaps and plans of one repository leave open."""

    def __init__(self, root: Path) -> None:
        self.root = root
        self.items: dict[str, Item] = {}
        self.milestones: dict[str, Milestone] = {}
        self.plans: dict[str, Plan] = {}
        self.roadmaps: dict[str, Roadmap] = {}
        self.waiting: dict[str, list[str]] = {}
        self.unreadable: list[str] = []
        self._ids: dict[str, set[str]] = {}
        self._issues: dict[str, set[str]] = {}
        self._seen_issues: set[str] = set()
        self._read()

    def relative(self, path: Path) -> str:
        return path.relative_to(self.root).as_posix()

    def _read(self) -> None:
        listing = git(
            "-C",
            str(self.root),
            "ls-files",
            "--cached",
            "--others",
            "--exclude-standard",
        )
        files = [self.root / name for name in listing.splitlines()]
        found = [p for p in files if p.name == "ROADMAP.md" and p.exists()]
        found.sort(key=lambda p: len(p.parts))
        folders = {p.parent for p in found} | {
            p.parent.parent for p in files if p.parent.name == "plan"
        }
        for path in found:
            self._try(self._read_roadmap, self._label(path.parent), path)
        for folder in sorted(folders):
            for path in sorted((folder / "plan").glob("*.md")):
                self._try(self._read_plan, self._label(folder), path)
        self._drop_other_versions()
        self._add_milestones_without_rows()
        for item in self.items.values():
            self._resolve(item)
        for item in self.items.values():
            for blocker in item.blockers:
                self.waiting.setdefault(blocker, []).append(item.key)

    def _try(self, read: Callable[[str, Path], None], group: str, path: Path) -> None:
        """Read one file. A file that cannot be read must not hide the others."""
        try:
            read(group, path)
        except Exception as error:
            self.unreadable.append(f"{self.relative(path)}: {describe(error)}")

    def _label(self, folder: Path) -> str:
        return "(root)" if folder == self.root else self.relative(folder)

    def _read_roadmap(self, group: str, path: Path) -> None:
        """Take the milestones of the first version that still has open ones."""
        lines = path.read_text(encoding="utf-8").splitlines()
        starts = [k for k, line in enumerate(lines) if line.startswith("## ")] + [
            len(lines)
        ]
        roadmap = Roadmap(path)
        self.roadmaps[group] = roadmap
        for begin, end in pairwise(starts):
            section = lines[begin:end]
            found = self._milestones_of(group, path, begin, section, roadmap)
            if all(DONE.match(m.state) for m in found.values()):
                continue
            if roadmap.version:
                roadmap.later.append(plain(section[0][3:]))
                continue
            roadmap.version = plain(section[0][3:])
            self.milestones.update(found)
            in_note = False
            for number, line in enumerate(section, begin + 1):
                goes_on = in_note and bool(line.strip()) and line[0] not in "|#"
                in_note = bool(re.match(r"^[¹²³⁴⁵⁶⁷⁸⁹]", line)) or goes_on
                if in_note:
                    roadmap.notes.append(
                        f"{self.relative(path)}:{number} {plain(line)}"
                    )

    def _milestones_of(
        self, group: str, path: Path, begin: int, section: list[str], roadmap: Roadmap
    ) -> dict[str, Milestone]:
        found: dict[str, Milestone] = {}
        for head, rows in tables(section):
            state = column(head, STATE)
            if head[0].lower() != "milestone":
                roadmap.undecided += (
                    len(rows) if column(head, ("kind",)) is not None else 0
                )
                continue
            for number, cells in rows:
                name = re.match(r"[\w.-]+", cells[0])
                if name and state is not None and len(cells) == len(head):
                    words = [
                        c
                        for k, c in enumerate(cells)
                        if k not in (0, state) and re.search(r"\w", c)
                    ]
                    where = f"{self.relative(path)}:{begin + number}"
                    found[name[0]] = Milestone(
                        group, cells[state], " | ".join(words), where
                    )
        return found

    def _read_plan(self, group: str, path: Path) -> None:
        lines = path.read_text(encoding="utf-8").splitlines()
        owners = [
            c for c in self.milestones if re.match(re.escape(c) + r"(-|$)", path.stem)
        ]
        code = re.match(r"[A-Z][A-Z0-9]*(-[A-Z]+)*-[A-Z]*\d+[A-Z]?(?=-|$)", path.stem)
        owner = max(owners, key=len) if owners else code[0] if code else path.stem
        order = [
            (number, plain(line))
            for number, line in enumerate(lines, 1)
            if line[:1] not in ("|", "#") and ORDER.search(line)
        ]
        plan = Plan(
            group, self.relative(path), self._status_of(lines), order, bool(owners)
        )
        self.plans[owner] = plan
        self._ids.setdefault(owner, set())
        work = [
            (head, rows, column(head, NEEDS), column(head, STATE))
            for head, rows in tables(lines)
            if head[0].lower() in WORK
        ]
        # A table with states says what is open; one without only details a part.
        has_states = any(
            needs is not None and state is not None for _, _, needs, state in work
        )
        for head, rows, needs, state in work:
            if state is None and (needs is None or has_states):
                continue
            for number, cells in rows:
                name = re.match(r"[A-Za-z]*\d[\w.]*(?=\s|$|:)", cells[0])
                if name and len(cells) == len(head):
                    plan.rows += 1
                    self._ids[owner].add(name[0])
                    self._read_row(
                        owner,
                        name[0],
                        cells,
                        needs,
                        state,
                        f"{plan.path}:{number}",
                        group,
                        lines,
                    )

    @staticmethod
    def _status_of(lines: list[str]) -> str:
        status: list[str] = []
        for start, line in enumerate(lines[:40]):
            if not re.match(r"^(- )?(\*\*)?(Status|Current|Next)\b", line):
                continue
            k = start
            while (
                k < len(lines)
                and lines[k].strip()
                and (k == start or not lines[k].startswith("- "))
            ):
                status.append(plain(lines[k]).removeprefix("- "))
                k += 1
        return " ".join(status)

    def _read_row(
        self,
        owner: str,
        name: str,
        cells: list[str],
        needs: int | None,
        state: int | None,
        where: str,
        group: str,
        lines: list[str],
    ) -> None:
        key = f"{owner} {name}"
        says = cells[state] if state is not None else ""
        wants = cells[needs] if needs is not None else ""
        self._seen_issues.update(re.findall(r"#(\d+)", " ".join(cells[:3])))
        if DONE.match(says) and not PARTLY.search(says):
            self.items.pop(key, None)
            return
        text = first_words(cells, (0, state, needs))
        issue = re.match(r"#(\d+)", text)
        if issue:
            self._issues.setdefault(issue[1], set()).add(key)
        if not text:
            title = re.compile(rf"^#+ .*\b{re.escape(name)}\b[\s.:—-]*(.+)")
            text = next((plain(m[1]) for line in lines if (m := title.match(line))), "")
        known = self.items.get(key)
        if known:
            known.state = says or known.state
            known.needs = known.needs or wants
        else:
            says = says or "no state in the table: read the plan"
            self.items[key] = Item(key, text, says, wants, where, group, owner)

    def _drop_other_versions(self) -> None:
        """Drop the plans that a roadmap with an open version does not list."""

        def listed(owner: str) -> bool:
            plan = self.plans[owner]
            roadmap = self.roadmaps.get(plan.group)
            return plan.listed or roadmap is None or not roadmap.version

        def is_open(owner: str) -> bool:
            milestone = self.milestones.get(owner)
            return milestone is None or not DONE.match(milestone.state)

        self.items = {
            k: i for k, i in self.items.items() if listed(i.owner) and is_open(i.owner)
        }

    def _add_milestones_without_rows(self) -> None:
        for code, m in self.milestones.items():
            if DONE.match(m.state) or any(i.owner == code for i in self.items.values()):
                continue
            others = [
                other
                for other in self.milestones
                if other != code
                and re.search(rf"(?<![\w-]){re.escape(other)}(?![\w-])", m.text)
            ]
            needs = "" if code in self.plans else " ".join(others)
            self.items[code] = Item(
                code, m.text, m.state, needs, m.where, m.group, code
            )

    def _named(self, text: str, owner: str) -> set[str]:
        """Find the rows of one plan that a text names, ranges included."""
        out = {w.rstrip(".") for w in re.findall(r"(?<![\w#.])[A-Za-z]*\d[\w.]*", text)}
        for a, b in re.findall(
            r"([A-Za-z]*[\d.]+)\s*(?:to|\u2013|-|…|\.\.)\s*([A-Za-z]*[\d.]+)", text
        ):
            first, last = re.match(r"(.*?)(\d+)$", a), re.match(r"(.*?)(\d+)$", b)
            if first and last and int(first[2]) < int(last[2]) < int(first[2]) + 200:
                out |= {
                    f"{first[1]}{n}" for n in range(int(first[2]), int(last[2]) + 1)
                }
        return {f"{owner} {name}" for name in self._ids.get(owner, set()) & out}

    def _steps(self, code: str, rest: str) -> set[str]:
        """Find the steps M08.10p and M08.10q that ED-M08.10p-q names."""
        m = re.match(r"(\.[\w.]*)(\w)(?:[\u2013-](\w)\b)?", rest)
        if not m:
            return set()
        stem, last = code.rsplit("-", 1)[-1] + m[1], m[3] or m[2]
        names = {stem + chr(c) for c in range(ord(m[2]), ord(last) + 1)}
        return {f"{code} {name}" for name in names & self._ids.get(code, set())}

    def _resolve(self, item: Item) -> None:
        """Turn the words of its needs into the open items they name."""
        text = item.needs
        if not re.search(r"\w", text):
            return
        codes = sorted({*self.milestones, *self.plans}, key=len, reverse=True)
        any_code = "|".join(rf"(?<![\w-]){re.escape(c)}(?![\w-])" for c in codes)
        parts: list[str] = re.split(f"({any_code})", text) if codes else [text]
        found = self._named(parts[0], item.owner)
        understood = bool(found) or len(parts) > 1
        for code, rest in zip(parts[1::2], parts[2::2], strict=True):
            steps = self._steps(code, rest)
            if steps:
                found |= steps
                continue
            rows = self._named(rest, code)
            # Without rows, the whole plan is meant, and the rest names its own.
            whole = {k for k, i in self.items.items() if i.owner == code}
            found |= rows or whole | self._named(rest, item.owner)
        for issue in re.findall(r"#(\d+)", text):
            found |= self._issues.get(issue, set())
            understood = understood or issue in self._seen_issues
        item.blockers = {f for f in found if f in self.items and f != item.key}
        item.unread = "" if understood else text

    def unblocks(self, key: str) -> set[str]:
        seen: set[str] = set()
        todo = [key]
        while todo:
            for other in self.waiting.get(todo.pop(), []):
                if other not in seen:
                    seen.add(other)
                    todo.append(other)
        return seen

    def chain(self, key: str, trail: tuple[str, ...] = ()) -> list[str]:
        """Find the longest line of items that wait for each other."""
        nexts = [k for k in self.waiting.get(key, []) if k not in trail and k != key]
        tails = [self.chain(k, (*trail, key)) for k in nexts]
        longest: list[str] = []
        for tail in tails:
            longest = max(longest, tail, key=len)
        return [key, *longest]


def print_in_flight(work: OpenWork) -> None:
    print("== IN FLIGHT")
    here = git("branch", "--show-current") or "(detached)"
    status = git("status", "--porcelain").splitlines()
    staged = sum(line[0] not in " ?" for line in status)
    print(f"branch {here}, {len(status)} uncommitted files, {staged} staged")
    branches: list[Branch] = []
    form = "--format=%(refname:short) %(committerdate:short)"
    for line in git(
        "for-each-ref", "refs/heads", "--sort=-committerdate", form
    ).splitlines()[:8]:
        name, date = line.rsplit(" ", 1)
        if name != here:
            lacks = int(git("rev-list", "--count", f"HEAD..{name}") or 0)
            ahead = int(git("rev-list", "--count", f"{name}..HEAD") or 0)
            branches.append(Branch(name, date, lacks, ahead))
    parent = min(
        (b for b in branches if b.ahead), key=lambda b: (b.ahead, b.lacks), default=None
    )
    for b in branches:
        has = (
            f"{b.lacks} commits are not in this branch"
            if b.lacks
            else "all of it is in this branch"
        )
        mark = (
            " <- the nearest: probably the parent, where this branch merges"
            if b is parent
            else ""
        )
        print(f"branch {b.name}, last {b.date}: {has}, which has {b.ahead} more{mark}")
    print(git("log", "-8", "--format=  %h %ad %s", "--date=short"))
    for owner, plan in work.plans.items():
        roadmap = work.roadmaps.get(plan.group)
        mine = [i for i in work.items.values() if i.owner == owner]
        if mine and not (roadmap and roadmap.version):
            rows = "; ".join(
                f"{i.key.split()[-1]} [{cut(i.state, 30)}] {cut(i.text, 70)}"
                for i in mine
            )
            print(f"plan outside the milestones: {plan.path} | {cut(plan.status, 260)}")
            print("  open:", cut(rows, 700))


def print_milestones(work: OpenWork, group: str, roadmap: Roadmap) -> None:
    print(
        f"\n== {group}: OPEN MILESTONES OF {roadmap.version} "
        f"({work.relative(roadmap.path)})"
    )
    for code, m in work.milestones.items():
        if m.group != group or DONE.match(m.state):
            continue
        print(f"{code} [{m.state}] {cut(m.text, 240)}")
        plan = work.plans.get(code)
        if plan is None:
            print("    no plan")
            continue
        print(f"    {plan.path} | {cut(plan.status, 330)}")
        if code in work.items:
            print(
                "    ! no open row could be read from its tables: "
                "READ THE PLAN for its next step"
            )
    for note in roadmap.notes:
        print("note", note)
    if roadmap.later:
        print("later versions, not shown:", ", ".join(roadmap.later))
    if roadmap.undecided:
        print(
            f"{roadmap.undecided} items of the roadmap belong to no milestone "
            "and wait for a decision"
        )


def print_items(work: OpenWork, group: str) -> None:
    mine = [i for i in work.items.values() if i.group == group]
    print(f"\n== {group}: NOTHING OPEN BLOCKS THESE, by what waits for them")
    for i in sorted(
        (i for i in mine if not i.blockers), key=lambda i: -len(work.unblocks(i.key))
    ):
        print(f"{i.key} [{cut(i.state, 60)}] {cut(i.text, 130)} <{i.where}>")
        waiting = work.unblocks(i.key)
        if waiting:
            outside = {k for k in waiting if work.items[k].owner != i.owner}
            print(
                f"    waiting: {len(waiting)}, of them {len(outside)} in other plans: "
                f"{cut(short(outside), 220)}"
            )
            print(f"    longest chain: {' > '.join(work.chain(i.key))}")
        if i.unread:
            print(f"    ! needs not understood, read them: {cut(i.unread, 200)}")
    print(f"\n== {group}: BLOCKED")
    for i in mine:
        if i.blockers:
            print(f"{i.key} {cut(i.text, 60)} <- {cut(short(i.blockers), 130)}")
    print(f"\n== {group}: LINES ABOUT ORDER (open each one in its context)")
    owners = {i.owner for i in mine}
    for owner, plan in work.plans.items():
        if owner in owners:
            for number, line in plan.order[:16]:
                print(f"{plan.path}:{number} {cut(line, 130)}")


def main() -> int:
    # Windows consoles default to an encoding without the characters we print.
    sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", newline="\n")
    top = git("rev-parse", "--show-toplevel")
    if not top:
        print("not in a Git repository", file=sys.stderr)
        return 1
    scope = " ".join(sys.argv[1:]).strip().lower()
    work = OpenWork(Path(top))
    if not work.roadmaps:
        print(
            "NO ROADMAP.md in this repository. Look for the plans and issues by hand."
        )
    chosen = [g for g in work.roadmaps if scope in g.lower()]
    if scope and not chosen:
        print(
            f"no project matches {scope!r}. Projects: {', '.join(work.roadmaps)}",
            file=sys.stderr,
        )
        return 1
    for problem in work.unreadable:
        print(f"! COULD NOT READ {problem}. Read it by hand, and say so in the answer.")
    print_in_flight(work)
    for group in chosen:
        roadmap = work.roadmaps[group]
        if roadmap.version:
            print_milestones(work, group, roadmap)
            print_items(work, group)
        elif scope:
            print(f"\n== {group}: no open milestone")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:
        sys.exit(f"FAILED, do not trust what is above. {describe(error)}")
