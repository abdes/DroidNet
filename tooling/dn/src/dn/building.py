# pyright: strict
"""Build projects of the repository in one MSBuild run."""

from __future__ import annotations

import json
import re
import shutil
import subprocess
import time
from collections.abc import Sequence
from dataclasses import dataclass, field
from pathlib import Path

from . import verdict
from .memory import Memory
from .processes import Ended, Stop, run_in_terminal
from .projects import Project
from .toolchain import VisualStudio


@dataclass(frozen=True)
class Build:
    projects: Sequence[Project]
    configuration: str
    studio: VisualStudio
    verbosity: str
    properties: Sequence[str] = ()
    aot: bool = False
    analyze: bool = False
    log: bool = False
    binary_log: bool = False
    given: Sequence[str] = ()
    """Arguments that go to MSBuild as they are."""
    arguments: list[str] = field(default_factory=list[str])
    """What was typed, to build the same again."""

    @property
    def name(self) -> str:
        return self.projects[0].name if len(self.projects) == 1 else "several"


class Builder:
    """Builds through a filter over the solution that has every project.

    MSBuild gives a project the same settings in a filter as in the whole solution,
    so one build uses what another one made.
    """

    def __init__(self, repository: Path, memory: Memory) -> None:
        self._repository = repository
        self._memory = memory
        self._solution = repository / "projects/Projects.sln"
        self._filter = memory.folder / "dn.slnf"
        self.errors = memory.folder / "errors.log"
        self.warnings = memory.folder / "warnings.log"

    def command(self, build: Build) -> list[str]:
        command = [
            str(build.studio.msbuild),
            str(self._filter),
            "/restore",
            "/m",
            "/nologo",
            "/tl:off",
            f"/v:{build.verbosity}",
            "/clp:Summary",
            f"/p:Configuration={build.configuration}",
            "/p:Platform=x64",
            "/p:PreferredToolArchitecture=x64",
            f"/flp8:LogFile={self.errors};ErrorsOnly",
            f"/flp9:LogFile={self.warnings};WarningsOnly",
        ]
        if build.aot:
            command.append("/p:CsWinRTAotOptimizerEnabled=true")
        if build.analyze:
            command.append("/p:RunAnalyzersDuringBuild=true")
        command += [f"/p:{each}" for each in build.properties]
        if build.log:
            command.append(
                f"/flp:LogFile={self._log(build, 'log')};Verbosity=detailed"
                ";PerformanceSummary;ShowTimestamp"
            )
        if build.binary_log:
            command.append(f"/bl:{self._log(build, 'binlog')}")
        return [*command, *build.given]

    def _log(self, build: Build, kind: str) -> Path:
        name = f"{time.strftime('%Y-%m-%d_%H-%M-%S')}_{build.name}.{kind}"
        return self._repository / "artifacts/logs" / name

    def run(self, build: Build, every_project: Sequence[Project]) -> int:
        if not self._solution_is_current(every_project):
            ended = self._generate_solution(build.studio)
            if ended.code or not self._solution_is_current(every_project):
                print(f"{self._solution} could not be made.")
                return ended.code or 1
        self._write_filter(build.projects)
        command = self.command(build)
        logs = [
            argument.split(";")[0].split("=" if "LogFile=" in argument else "/bl:")[1]
            for argument in command
            if argument.startswith(("/flp:", "/bl:"))
        ]
        if logs:
            Path(logs[0]).parent.mkdir(parents=True, exist_ok=True)
        started = time.time()
        ended = run_in_terminal(
            command,
            folder=self._repository,
            variables=build.studio.environment(),
            end_at_second=True,
        )
        self._remember(build, started, ended, logs)
        took = _duration(time.time() - started)
        if ended.stop is Stop.BY_PERSON:
            verdict.say("STOPPED", verdict.UNSURE, f" after {took}")
        else:
            word, colour = (
                ("BUILD FAILED", verdict.BAD) if ended.code else ("BUILT", verdict.GOOD)
            )
            verdict.say(word, colour, f" in {took}")
        for log in logs:
            print(f"Log: {log}")
        return ended.code or (1 if ended.stop else 0)

    def _remember(
        self, build: Build, started: float, ended: Ended, logs: list[str]
    ) -> None:
        content = self._memory.content
        content["last_build"] = {
            "visual_studio": str(build.studio.path),
            "configuration": build.configuration,
            "arguments": build.arguments,
        }
        content.setdefault("aot", {})[build.configuration] = build.aot
        if logs:
            content["last_log"] = logs[0]
        if ended.code == 0 and ended.stop is None:
            stems = [project.path.stem for project in build.projects]
            self._memory.remember_built(stems, build.configuration, started)
        self._memory.save()

    def _write_filter(self, projects: Sequence[Project]) -> None:
        home = self._solution.parent
        listed = [str(project.path.relative_to(home)) for project in projects]
        up = Path(
            *[".."] * len(self._filter.parent.relative_to(self._repository).parts)
        )
        solution = up / self._solution.relative_to(self._repository)
        content = {"solution": {"path": str(solution), "projects": listed}}
        self._filter.parent.mkdir(parents=True, exist_ok=True)
        text = json.dumps(content, indent=2)
        self._filter.write_text(text, encoding="utf-8", newline="\n")

    def _solution_is_current(self, projects: Sequence[Project]) -> bool:
        if not self._solution.is_file():
            return False
        text = self._solution.read_text(encoding="utf-8-sig")
        listed = set(re.findall(r'"([^"]+\.(?:csproj|vcxproj))"', text))
        home = self._solution.parent
        return {name.lower() for name in listed} == {
            str(project.path.relative_to(home)).lower() for project in projects
        }

    def _generate_solution(self, studio: VisualStudio) -> Ended:
        print("A project was added or removed: making projects/Projects.sln again")
        return self.make_solution(
            studio, "-Scope", "projects", "-SolutionPath", str(self._solution)
        )

    def make_solution(self, studio: VisualStudio, *arguments: str) -> Ended:
        script = self._repository / "tooling/GenerateSolution.ps1"
        shell = [shutil.which("pwsh") or "pwsh", "-NoProfile", "-File", str(script)]
        chosen = ["-VisualStudio", str(studio.path)]
        return run_in_terminal([*shell, *arguments, *chosen], folder=self._repository)

    def clean(self, projects: Sequence[Project]) -> None:
        """Delete the output of these projects, in both configurations."""
        for home in ("bin", "obj"):
            folder = self._repository / "artifacts" / home
            for project in projects:
                output = folder / project.path.stem
                if output.is_dir():
                    shutil.rmtree(output)


def shown(command: Sequence[str]) -> str:
    return subprocess.list2cmdline(command)


def _duration(seconds: float) -> str:
    minutes, rest = divmod(round(seconds), 60)
    return f"{minutes} min {rest} s" if minutes else f"{rest} s"
