# pyright: strict
"""Run built test programs, one after the other, in the terminal."""

from __future__ import annotations

import time
import xml.etree.ElementTree as ElementTree
from collections.abc import Sequence
from dataclasses import dataclass
from enum import Enum
from pathlib import Path

from .memory import Memory
from .outputs import Program, when
from .processes import Stop, run_in_terminal
from .toolchain import VisualStudio

NO_TEST_RAN = 8
LONGEST_FILTER = 8000


class Result(Enum):
    PASSED = "passed"
    FAILED = "failed"
    EMPTY = "no test"
    STOPPED = "stopped"


@dataclass(frozen=True)
class Outcome:
    result: Result
    ran: int = 0
    failed: Sequence[str] = ()
    """The full names of the tests that failed."""


@dataclass(frozen=True)
class Options:
    only: str = ""
    seconds: float = 300
    given: Sequence[str] = ()
    failed_only: bool = False


class Tester:
    def __init__(self, repository: Path, memory: Memory) -> None:
        self._repository = repository
        self._memory = memory
        self._results = memory.folder / "tests"

    def has_passed(self, program: Program, only: str) -> str | None:
        """Say so when it passed and was not built differently since."""
        last = self._memory.test(program.key)
        if (
            last is None
            or not last["passed"]
            or last["only"] not in ("", only)
            or last["program"] != program.fingerprint()
        ):
            return None
        return f"passed {when(last['ended'])}, and was not built since"

    def failed(self, program: Program) -> bool:
        last = self._memory.test(program.key)
        return last is not None and not last["passed"]

    def run(
        self, program: Program, options: Options, studio: VisualStudio | None
    ) -> Outcome:
        results = self._results / f"{program.key.replace('/', '_')}.trx"
        results.parent.mkdir(parents=True, exist_ok=True)
        results.unlink(missing_ok=True)
        wanted = self._filter(program, options)
        if program.is_native_test:
            if studio is None:
                print("vstest needs a Visual Studio: use one first.")
                return Outcome(Result.FAILED)
            command = self._native(program, studio, wanted, results)
        else:
            command = [str(program.file), "--progress", "off", "--report-trx"]
            command += ["--report-trx-filename", results.name]
            command += ["--results-directory", str(results.parent)]
            if wanted:
                command += ["--filter", wanted]
        ended = run_in_terminal(
            [*command, *options.given],
            folder=self._repository,
            seconds=options.seconds,
            end_at_second=True,
            has_window=not program.is_native_test and program.has_window,
        )
        if ended.stop is Stop.BY_PERSON:
            return Outcome(Result.STOPPED)
        failed, ran = _read(results)
        if ended.stop is None and (
            ended.code == NO_TEST_RAN or (ended.code == 0 and ran == 0)
        ):
            return Outcome(Result.EMPTY)
        passed = ended.code == 0 and ended.stop is None
        if ended.stop:
            print(ended.stop.value)
        self._remember(program, options, passed, failed)
        return Outcome(
            Result.PASSED if passed else Result.FAILED, ran or 0, tuple(failed)
        )

    def _filter(self, program: Program, options: Options) -> str:
        last = self._memory.test(program.key)
        if options.failed_only and last:
            names = "|".join(f"FullyQualifiedName={name}" for name in last["failed"])
            # Too many for one command, or it failed without naming a test: run it all.
            return names if len(names) < LONGEST_FILTER else ""
        return f"FullyQualifiedName~{options.only}" if options.only else ""

    def _native(
        self, program: Program, studio: VisualStudio, wanted: str, results: Path
    ) -> list[str]:
        stem = program.project.path.stem
        made = self._repository / "artifacts/obj" / stem / program.file.parent.name
        command = [str(studio.vstest), str(program.file), "/Platform:x64"]
        command.append(f"/Settings:{made / f'{stem}.runsettings'}")
        command.append(f"/Logger:trx;LogFileName={results.name}")
        command.append(f"/ResultsDirectory:{results.parent}")
        return [*command, f"/TestCaseFilter:{wanted}"] if wanted else command

    def _remember(
        self, program: Program, options: Options, passed: bool, failed: list[str]
    ) -> None:
        self._memory.remember_test(
            program.key,
            {
                "program": program.fingerprint(),
                # Passing the failed tests alone does not say that all pass.
                "only": "the failed tests" if options.failed_only else options.only,
                "passed": passed,
                "ended": time.time(),
                "failed": failed,
            },
        )
        self._memory.save()


def _read(results: Path) -> tuple[list[str], int | None]:
    """Return the names of the failed tests, and how many ran."""
    if not results.is_file():
        return [], None
    root = ElementTree.parse(results).getroot()
    space = {"t": root.tag.partition("}")[0].lstrip("{")}
    names: dict[str, str] = {}
    for test in root.iterfind(".//t:UnitTest", space):
        method = test.find("t:TestMethod", space)
        if method is not None:
            name = method.get("name", "").partition("(")[0].strip()
            names[test.get("id", "")] = f"{method.get('className')}.{name}"
    ran = list(root.iterfind(".//t:UnitTestResult", space))
    failed = {
        names.get(test.get("testId", ""), "")
        for test in ran
        if test.get("outcome") == "Failed"
    }
    return sorted(failed - {""}), len(ran)
