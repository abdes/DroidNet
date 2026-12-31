# pyright: strict
"""Do what the commands say."""

from __future__ import annotations

import os
import subprocess
from collections.abc import Callable, Iterable, Sequence
from dataclasses import dataclass, field
from pathlib import Path

from prompt_toolkit.output import create_output

from . import editors, toolchain, verdict
from .building import Build, Builder, shown
from .commands import (
    COMMANDS,
    CONFIGURATIONS,
    OPTIONS_WITH_VALUE,
    VERBOSITIES,
    find_file,
    find_folder,
    split,
)
from .memory import Memory
from .outputs import CONFIGURATIONS as EVERY_CONFIGURATION
from .outputs import Outputs, Program, when
from .projects import (
    Kind,
    Project,
    containing,
    edited_files,
    home_of,
    tests_of,
)
from .settings import Settings
from .starting import Starter, usual_arguments
from .testing import Options, Outcome, Result, Tester
from .toolchain import VisualStudio

DID_NOT_START = 2
USUAL_VERBOSITY = "minimal"
SHARED_BUILD_FILES = (".props", ".targets", "global.json", "nuget.config")

Ask = Callable[[str, Iterable[tuple[str, str]]], str | None]
"""Asks a question and returns the letter of the answer, or None."""


class CannotStartError(Exception):
    """The command does not say something it has to say."""


@dataclass
class Words:
    """The arguments of a command, sorted out."""

    names: list[str] = field(default_factory=list[str])
    configuration: str | None = None
    options: dict[str, list[str]] = field(default_factory=dict[str, list[str]])
    given: list[str] | None = None

    @classmethod
    def sort(cls, arguments: Sequence[str]) -> Words:
        words = cls()
        rest = iter(arguments)
        for word in rest:
            if word == "--":
                words.given = list(rest)
            elif word in CONFIGURATIONS:
                words.configuration = word.capitalize()
            elif word in OPTIONS_WITH_VALUE or word == "--verbosity":
                value = next(rest, None)
                if value is None:
                    raise CannotStartError(f"{word} needs a value.")
                words.options.setdefault(word, []).append(value)
            elif word.startswith("--"):
                words.options[word] = []
            else:
                words.names.append(word)
        return words

    def value(self, option: str) -> str | None:
        values = self.options.get(option)
        return values[-1] if values else None


class Session:
    """The state that lasts from one command to the next, and the commands."""

    def __init__(
        self,
        repository: Path,
        projects: Sequence[Project],
        studios: Sequence[VisualStudio],
        settings: Settings,
        ask: Ask,
    ) -> None:
        self.repository = repository
        self.take(projects)
        self.outputs = Outputs(repository)
        self.memory = Memory(self.outputs.artifacts / "dn")
        self.tester = Tester(repository, self.memory)
        self.starter = Starter()
        self.studios = studios
        self.next_line: str | None = None
        self._builder = Builder(repository, self.memory)
        self._ask = ask
        self._settings = settings
        choices = settings.choices
        self._verbosity = choices.get("verbosity", USUAL_VERBOSITY)
        last = self.memory.last_build
        self._configuration = choices.get("configuration") or (
            last["configuration"] if last else self.outputs.newest_configuration()
        )
        self._wanted_studio = choices.get("visual_studio") or (
            last["visual_studio"] if last else None
        )
        self._studio = toolchain.decide(self.studios, self._wanted_studio)

    def take(self, projects: Sequence[Project]) -> None:
        """Take the projects there are now, for the next commands."""
        self.projects = projects
        self._by_name = {project.name: project for project in projects}

    @property
    def _editor_in_use(self) -> str:
        return self._settings.choices.get("editor", editors.VISUAL_STUDIO)

    # What the prompt shows.

    def status(self) -> str:
        studio = f"Visual Studio {self._studio or 'not chosen yet'}"
        output = (
            ""
            if self._verbosity == USUAL_VERBOSITY
            else f" · output: {self._verbosity}"
        )
        editor = f"editor: {editors.NAMES[self._editor_in_use]}"
        return f"{self._configuration} · {studio} · {editor}{output}"

    def place(self) -> str:
        """Return the current folder; the repository itself is not worth saying."""
        folder = Path.cwd()
        if folder == self.repository:
            return ""
        if folder.is_relative_to(self.repository):
            return folder.relative_to(self.repository).as_posix()
        return str(folder)

    # Commands. Each returns 0 when all is well.

    def run(self, line: str) -> int:
        self.next_line = None
        command, *arguments = (word.text for word in split(line))
        actions: dict[str, Callable[[list[str]], int]] = {
            "build": self.build,
            "test": self.test,
            "run": self.start,
            "open": self.open,
            "pack": self.pack,
            "use": self.use,
            "show": self.show,
            "cd": self.go,
            "cat": self.print_files,
            "cls": self.clear,
            "help": self.explain,
        }
        try:
            return actions[command](arguments)
        except CannotStartError as error:
            print(error)
            return DID_NOT_START

    def build(self, arguments: list[str]) -> int:
        last = self.memory.last_build
        if not arguments and last:
            arguments = last["arguments"]
            print("build", *arguments)
        words = Words.sort(arguments)
        if not words.names:
            raise CannotStartError("Build what? For example: build affected")
        projects = self._to_build(words)
        if not projects:
            return 0
        code = self._build(projects, words, arguments)
        if code:
            self.next_line = None
        return code

    def test(self, arguments: list[str], repeat_passed: bool = True) -> int:
        """Run tests; without repeating, not those that passed since their build."""
        words = Words.sort(arguments)
        tests, left_out = self._to_test(words)
        if not tests:
            print("There is no test to run.")
            _say_left_out(left_out)
            return DID_NOT_START
        if "--build" in words.options:
            code = self._build(tests, Words(configuration=words.configuration), [])
            if code:
                return code
            words.configuration = words.configuration or self._configuration
        configuration = words.configuration or self._last_configuration(tests)
        missing = [t for t in tests if not self.outputs.programs(t, configuration)]
        if missing:
            names = ", ".join(test.name for test in missing)
            print(f"Never built in {configuration}: {names}")
            answers = [("y", "Yes"), ("n", "No")]
            if self._ask("Build them now?", answers) != "y":
                return DID_NOT_START
            code = self._build(missing, Words(configuration=configuration), [])
            if code:
                return code
        programs = [
            program
            for test in tests
            for program in self.outputs.programs(test, configuration)
        ]
        if "failed" in words.names:
            programs = [each for each in programs if self.tester.failed(each)]
        options = self._test_options(words)
        if not repeat_passed:
            programs = self._without_passed(programs, options)
            if not programs:
                print("Nothing to run.")
                return 0
        return self._run_tests(programs, options, left_out)

    def start(self, arguments: list[str]) -> int:
        words = Words.sort(arguments)
        if len(words.names) != 1:
            raise CannotStartError("Start which program? For example: run editor")
        project = self._project(words.names[0])
        if "--build" in words.options:
            code = self._build([project], Words(configuration=words.configuration), [])
            if code:
                return code
            words.configuration = words.configuration or self._configuration
        configuration = words.configuration or self._last_configuration([project])
        programs = self.outputs.programs(project, configuration)
        if not programs:
            question = f"{project.name} was never built in {configuration}. Build it?"
            if self._ask(question, [("y", "Yes"), ("n", "No")]) != "y":
                return DID_NOT_START
            code = self._build([project], Words(configuration=configuration), [])
            programs = self.outputs.programs(project, configuration)
            if code or not programs:
                return code or DID_NOT_START
        program = programs[-1]
        print(f"{self._built(program)} · {program.file.name}")
        usual = usual_arguments(program)
        given = usual if words.given is None else subprocess.list2cmdline(words.given)
        return self.starter.start(program, given)

    def open(self, arguments: list[str]) -> int:
        words = Words.sort(arguments)
        if len(words.names) != 1:
            raise CannotStartError("Open what? For example: open editor, or open .")
        name = words.names[0]
        folder = Path.cwd() if name == "." else self._project(name).path.parent
        home = home_of(list(self.projects), folder)
        editor = self._editor_in_use
        if editor != editors.VISUAL_STUDIO:
            program = self._editor(editor)
            editors.open_folder(program, folder if name == "." or not home else home)
            return 0
        if home is None or not home.is_relative_to(self.repository):
            raise CannotStartError("There is no project here to make a solution of.")
        if home == self.repository:
            home = self.repository / "projects"
        studio = self._choose_studio(None)
        if studio is None:
            return DID_NOT_START
        return self._builder.make_solution(studio, "-Scope", str(home), "-Launch").code

    def _editor(self, name: str) -> Path:
        program = editors.find(name)
        if program is None or not program.is_file():
            raise CannotStartError(f"{name} is not installed, or not on the PATH.")
        return program

    def pack(self, arguments: list[str]) -> int:
        words = Words.sort(arguments)
        if not words.names:
            raise CannotStartError("Pack what? For example: pack storage")
        projects = [self._project(name) for name in words.names]
        words.configuration = "Release"
        words.given = ["/t:Pack"]
        return self._build(projects, words, [])

    def use(self, arguments: list[str]) -> int:
        what = arguments[0] if arguments else ""
        choices = self._settings.choices
        studio = toolchain.with_edition(self.studios, what)
        if what in CONFIGURATIONS:
            self._configuration = choices["configuration"] = what.capitalize()
        elif what in VERBOSITIES:
            self._verbosity = choices["verbosity"] = what
        elif what in editors.EDITORS:
            if what != editors.VISUAL_STUDIO:
                self._editor(what)
            elif not any(studio.devenv.is_file() for studio in self.studios):
                raise CannotStartError("Visual Studio is not installed.")
            choices["editor"] = what
        elif studio:
            self._studio = studio
            choices["visual_studio"] = str(studio.path)
            self._warn_about_studio(studio)
        else:
            raise CannotStartError("Use what? For example: use debug, or use zed")
        self._settings.save()
        return 0

    def show(self, arguments: list[str]) -> int:
        what, *names = arguments or [""]
        if what == "builds":
            self._show_builds(names)
        elif what == "errors":
            self._show_errors()
        elif what == "log":
            log = self.memory.content.get("last_log")
            if not log or not Path(log).is_file():
                raise CannotStartError("No build wrote a log. Add --log to a build.")
            os.startfile(log)
        else:
            raise CannotStartError("Show what? builds, errors or log")
        return 0

    def go(self, arguments: list[str]) -> int:
        folder = self.repository
        if arguments:
            folder = find_folder(arguments[0], self.repository) or Path(arguments[0])
        try:
            os.chdir(folder)
        except OSError as error:
            raise CannotStartError(error.strerror or str(error)) from error
        return 0

    def print_files(self, arguments: list[str]) -> int:
        if not arguments:
            raise CannotStartError("Print which file? For example: cat readme")
        for name in arguments:
            file = find_file(name, self.repository)
            if file is None:
                raise CannotStartError(f"There is no file {name}.")
            content = file.read_bytes()
            if b"\0" in content[:8000]:
                raise CannotStartError(f"{name} is not text.")
            text = content.decode("utf-8-sig", errors="replace").replace("\r\n", "\n")
            print(text, end="" if text.endswith("\n") else "\n")
        return 0

    def clear(self, arguments: list[str]) -> int:
        output = create_output()
        output.write_raw("\x1b[H\x1b[2J\x1b[3J")
        output.flush()
        return 0

    def explain(self, arguments: list[str]) -> int:
        for name, command in COMMANDS.items():
            if not arguments or name in arguments:
                print(f"  {name:<8}{command.summary}")
        for name in arguments:
            command = COMMANDS[name]
            for word, meaning in {**command.words, **command.options}.items():
                print(f"    {word:<14}{meaning}")
        return 0

    # Which projects a command means.

    def _project(self, name: str) -> Project:
        project = self._by_name.get(name)
        if project is None:
            raise CannotStartError(f"There is no project {name}.")
        return project

    def edited(self) -> list[Project]:
        """Return the projects with edits that are not committed."""
        files = edited_files(self.repository)
        shared = [file for file in files if file.lower().endswith(SHARED_BUILD_FILES)]
        found = containing(list(self.projects), self.repository, files)
        shared = [
            file
            for file in shared
            if not containing(list(self.projects), self.repository, [file])
        ]
        if shared:
            print("In no project, only build all covers it:", ", ".join(shared))
        return [project for project in found if project.kind is not Kind.BENCHMARK]

    def _to_build(self, words: Words) -> list[Project]:
        groups: dict[str, Callable[[Project], bool]] = {
            "all": lambda project: project.kind is not Kind.BENCHMARK,
            "apps": lambda project: project.kind is Kind.PROGRAM,
            "tests": lambda project: project.kind is Kind.TEST,
            "benchmarks": lambda project: project.kind is Kind.BENCHMARK,
        }
        found: list[Project] = []
        for name in words.names:
            if name in groups:
                found += filter(groups[name], self.projects)
            elif name == "affected":
                found += self._affected_to_build()
            else:
                found.append(self._project(name))
        if "--tests" in words.options:
            found += tests_of(list(self.projects), found)
        return list(dict.fromkeys(found))

    def _affected_to_build(self) -> list[Project]:
        edited = self.edited()
        if not edited:
            print("No project has edits.")
            return []
        tests = tests_of(list(self.projects), edited)
        print("Edited:", ", ".join(project.name for project in edited))
        print("Their tests:", ", ".join(test.name for test in tests) or "none")
        if any(not test.is_ui_test for test in tests):
            self.next_line = "test affected --build"
        return edited

    def _to_test(self, words: Words) -> tuple[list[Project], list[Project]]:
        """Return the tests to run, and the UI tests that are left out."""
        every = list(self.projects)
        named: list[Project] = []
        found: list[Project] = []
        for name in words.names:
            if name in ("all", "failed"):
                found += [project for project in every if project.kind is Kind.TEST]
            elif name == "benchmarks":
                named += [
                    project for project in every if project.kind is Kind.BENCHMARK
                ]
            elif name == "affected":
                found += tests_of(every, self.edited())
            else:
                project = self._project(name)
                if project.kind in (Kind.TEST, Kind.BENCHMARK):
                    named.append(project)
                else:
                    found += tests_of(every, [project])
        if not words.names:
            raise CannotStartError("Test what? For example: test affected --build")
        if "failed" in words.names:
            configuration = words.configuration or self._last_configuration(found)
            named += [
                project
                for project in found
                for program in self.outputs.programs(project, configuration)
                if self.tester.failed(program)
            ]
            return list(dict.fromkeys(named)), []
        left_out = [
            test
            for test in dict.fromkeys(found)
            if test.is_ui_test
            and test not in named
            and "--with-ui" not in words.options
        ]
        chosen = [test for test in dict.fromkeys(found + named) if test not in left_out]
        return chosen, left_out

    def _last_configuration(self, projects: Sequence[Project]) -> str:
        """Return the configuration these were built in last."""

        def built(configuration: str) -> float:
            return max(
                (self._built_at(project, configuration) for project in projects),
                default=0,
            )

        best = max(EVERY_CONFIGURATION, key=built)
        return best if built(best) else self._configuration

    def _built_at(self, project: Project, configuration: str) -> float:
        compiled = self.outputs.compiled(project, configuration)
        if not compiled:
            return 0
        return max(compiled, self.memory.built(project.path.stem, configuration))

    def _built(self, program: Program) -> str:
        at = self._built_at(program.project, program.configuration)
        return f"{program.configuration}, built {when(at)}"

    # Building.

    def _build(
        self, projects: Sequence[Project], words: Words, arguments: list[str]
    ) -> int:
        studio = self._choose_studio(words.value("--vs"))
        if studio is None:
            return DID_NOT_START
        last = self.memory.last_build
        build = Build(
            projects=projects,
            configuration=words.configuration or self._configuration,
            studio=studio,
            verbosity=words.value("--verbosity") or self._verbosity,
            properties=words.options.get("--property", []),
            aot="--aot" in words.options,
            analyze="--analyze" in words.options,
            log="--log" in words.options,
            binary_log="--binlog" in words.options,
            given=words.given or [],
            arguments=arguments or (last["arguments"] if last else []),
        )
        if "--dry-run" in words.options:
            print(shown(self._builder.command(build)))
            return 0
        if not self._wait_for_programs(build):
            return DID_NOT_START
        self._warn_about_aot(build)
        if "--clean" in words.options:
            self._builder.clean(projects)
        names = [project.name for project in projects]
        what = ", ".join(names) if len(names) <= 6 else f"{len(names)} projects"
        print(f"{build.configuration} · {studio} · {what}", flush=True)
        return self._builder.run(build, self.projects)

    def _choose_studio(self, name: str | None) -> VisualStudio | None:
        """Take the first that is known: typed, last build, shell; or ask."""
        if name:
            studio = toolchain.with_edition(self.studios, name)
            if studio is None:
                known = ", ".join(each.edition for each in self.studios)
                raise CannotStartError(f"No Visual Studio {name}. There is: {known}")
            self._warn_about_studio(studio)
            return studio
        if self._studio is None:
            if not self.studios:
                raise CannotStartError("No Visual Studio with a 64-bit MSBuild here.")
            if self._wanted_studio:
                print(f"{self._wanted_studio} is not installed any more.")
            answers = [
                (str(number), f"{studio}    {studio.path}")
                for number, studio in enumerate(self.studios, 1)
            ]
            answer = self._ask("Build with which Visual Studio?", answers)
            if answer:
                self._studio = self.studios[int(answer) - 1]
        return self._studio

    def _warn_about_studio(self, studio: VisualStudio) -> None:
        last = self.memory.last_build
        if last and Path(last["visual_studio"]) != studio.path:
            print(
                f"The last build used {Path(last['visual_studio']).name}."
                " The C++ of interop will be compiled again."
            )

    def _warn_about_aot(self, build: Build) -> None:
        before = self.memory.content.get("aot", {}).get(build.configuration)
        if before is not None and before != build.aot:
            how = "with" if before else "without"
            print(
                f"The last {build.configuration} build was {how} AOT."
                " All the C# will be compiled again."
            )

    def _wait_for_programs(self, build: Build) -> bool:
        """Windows does not let the files of a running program be replaced."""
        while True:
            running = [
                program.file.stem
                for project in build.projects
                for program in self.outputs.programs(project, build.configuration)
                if program.is_running
            ]
            if not running:
                return True
            print(f"Running from this build: {', '.join(running)}")
            answers = [("y", "It is closed: build"), ("n", "Do not build")]
            if self._ask("Close it first.", answers) != "y":
                return False

    # Testing.

    @staticmethod
    def _test_options(words: Words) -> Options:
        seconds = words.value("--timeout") or "300"
        if not seconds.isdigit() or not int(seconds):
            raise CannotStartError("--timeout is a number of seconds.")
        return Options(
            only=words.value("--only") or "",
            seconds=int(seconds),
            given=words.given or [],
            failed_only="failed" in words.names,
        )

    def _without_passed(
        self, programs: Sequence[Program], options: Options
    ) -> list[Program]:
        left: list[Program] = []
        for program in programs:
            passed = self.tester.has_passed(program, options.only)
            if passed:
                print(f"{program.project.name} {passed}.")
            else:
                left.append(program)
        return left

    def _run_tests(
        self,
        programs: Sequence[Program],
        options: Options,
        left_out: Sequence[Project],
    ) -> int:
        results: list[tuple[str, Outcome]] = []
        for program in programs:
            name = program.project.name
            print(f"{self._built(program)} · {name}", flush=True)
            outcome = self.tester.run(program, options, self._studio)
            print()
            if outcome.result is Result.STOPPED:
                verdict.say("STOPPED", verdict.UNSURE, f"  {name}")
                return 1
            results.append((name, outcome))
        if any(outcome.result is Result.FAILED for _, outcome in results):
            self.next_line = "test failed --build"
        return _conclude(results, options, left_out)

    # Showing.

    def _show_builds(self, names: Sequence[str]) -> None:
        projects = [self._project(name) for name in names if name != "apps"]
        if "apps" in names:
            projects += [each for each in self.projects if each.kind is Kind.PROGRAM]
        print(f"{'Last built':<58}{'Release':<20}Debug")
        for project in projects or self.projects:
            times = [self._built_at(project, each) for each in EVERY_CONFIGURATION]
            release, debug = (when(at) if at else "-" for at in times)
            print(f"  {project.name:<56}{release:<20}{debug}")

    def _show_errors(self) -> None:
        texts = [
            file.read_text(encoding="utf-8-sig").strip()
            for file in (self._builder.errors, self._builder.warnings)
            if file.is_file()
        ]
        print("\n".join(filter(None, texts)) or "The last build had none.")


def _conclude(
    results: Sequence[tuple[str, Outcome]],
    options: Options,
    left_out: Sequence[Project],
) -> int:
    """Say at the end, in colour, what every program did, and then the answer."""
    width = max((len(name) for name, _ in results), default=0)
    for name, outcome in results:
        if outcome.result is Result.PASSED:
            verdict.say("PASSED ", verdict.GOOD, f" {name:<{width}}  {outcome.ran}")
        elif outcome.result is Result.EMPTY:
            verdict.say("NO TEST", verdict.UNSURE, f" {name}")
        else:
            count = f"{len(outcome.failed)} of {outcome.ran}" if outcome.failed else ""
            verdict.say("FAILED ", verdict.BAD, f" {name:<{width}}  {count}")
            for test in outcome.failed:
                verdict.say(f"          {test.rpartition('.')[2]}", verdict.BAD)
    _say_left_out(left_out)
    failed = [each for _, each in results if each.result is Result.FAILED]
    empty = [each for _, each in results if each.result is Result.EMPTY]
    ran = sum(outcome.ran for _, outcome in results)
    tests = sum(len(outcome.failed) for outcome in failed)
    print()
    if failed:
        what = f"{tests} OF {ran} TESTS" if tests else f"{len(failed)} PROGRAMS"
        verdict.say(f"{what} FAILED", verdict.BAD)
        return 1
    # With --only, some programs have no such test; it is a mistake when none has.
    if empty and not (options.only and len(empty) < len(results)):
        verdict.say("NOT EVERYTHING RAN", verdict.BAD)
        return 1
    what = "THE TEST" if ran == 1 else f"ALL {ran} TESTS"
    verdict.say(f"{what} PASSED", verdict.GOOD)
    return 0


def _say_left_out(tests: Sequence[Project]) -> None:
    for test in tests:
        verdict.say("LEFT OUT", verdict.UNSURE, f" {test.name}  a UI test: --with-ui")
