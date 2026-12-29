"""Behavioral checks for the repository's build and test entry points."""

from __future__ import annotations

import contextlib
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from collections.abc import Iterator, Mapping
from pathlib import Path
from unittest.mock import patch

from tooling.scripts.msbuild import query_msbuild_properties, visual_studio_tool
from tooling.scripts.traversal.runner import TraversalConfig, TraversalRunner
from tooling.scripts.traversal.task_registry import (
    TaskInvocation,
    TaskRegistry,
    TraversalContext,
)
from tooling.scripts.traversal.tasks.invoke_tests import invoke_tests
from tooling.scripts.traversal.tasks.new_package import new_package

ROOT = Path(__file__).resolve().parents[2]


WINDOWS_POWERSHELL = unittest.skipUnless(
    os.name == "nt" and shutil.which("pwsh"), "Windows PowerShell 7 required"
)


class BuildWrapper:
    """A copy of tooling/Build.ps1 in an empty repository with fake tools."""

    def __init__(self, root: Path) -> None:
        self.root = root
        (root / "tooling").mkdir()
        shutil.copy(ROOT / "tooling/Build.ps1", root / "tooling")

    def installation(self, edition: str, msbuild: str = "amd64/MSBuild.exe") -> Path:
        """Create a Visual Studio folder that holds only MSBuild."""
        folder = self.root / "Microsoft Visual Studio" / "18" / edition
        executable = folder / "MSBuild/Current/Bin" / msbuild
        executable.parent.mkdir(parents=True, exist_ok=True)
        executable.touch()
        return folder

    def built_with(self, installation: Path, configuration: str, time: int) -> None:
        """Leave the compiler log of a C++ build, in capitals as MSBuild does."""
        log = (
            self.root
            / f"artifacts/obj/Native/{configuration}/Native.tlog/CL.read.1.tlog"
        )
        log.parent.mkdir(parents=True)
        header = str(installation / "VC/Tools/MSVC/include/vector").upper()
        log.write_text(f"^{self.root}\\A.CPP\n{header}\n", encoding="utf-16")
        os.utime(log, (time, time))

    def preview(self, *arguments: str, shell: Path) -> subprocess.CompletedProcess[str]:
        """Run the wrapper in a shell opened for an installation, without building."""
        script = str(self.root / "tooling/Build.ps1")
        return subprocess.run(
            [
                "pwsh",
                "-NoProfile",
                "-File",
                script,
                "-Solution",
                "Probe.csproj",
                "-WhatIf",
                *arguments,
            ],
            env={**os.environ, "VSINSTALLDIR": str(shell)},
            capture_output=True,
            text=True,
            check=False,
        )


@contextlib.contextmanager
def build_wrapper() -> Iterator[BuildWrapper]:
    """Give a wrapper whose repository is deleted afterwards."""
    with tempfile.TemporaryDirectory() as directory:
        yield BuildWrapper(Path(directory).resolve())


class WindowsBuildTools(unittest.TestCase):
    def setUp(self):
        visual_studio_tool.cache_clear()
        self.addCleanup(visual_studio_tool.cache_clear)

    def test_discovery_selects_only_amd64_msbuild(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "Bin/amd64/MSBuild.exe"
            executable.parent.mkdir(parents=True)
            executable.touch()
            result = subprocess.CompletedProcess([], 0, stdout=str(executable))
            with patch(
                "tooling.scripts.msbuild.subprocess.run", return_value=result
            ) as run:
                self.assertEqual(visual_studio_tool("msbuild"), executable)
            self.assertEqual(
                run.call_args.args[0][-1], r"MSBuild\**\Bin\amd64\MSBuild.exe"
            )

    def test_discovery_rejects_32bit_result_without_fallback(self):
        with tempfile.TemporaryDirectory() as directory:
            executable = Path(directory) / "Bin/MSBuild.exe"
            executable.parent.mkdir()
            executable.touch()
            result = subprocess.CompletedProcess([], 0, stdout=str(executable))
            with (
                patch(
                    "tooling.scripts.msbuild.subprocess.run", return_value=result
                ) as run,
                self.assertRaisesRegex(RuntimeError, "requires 64-bit MSBuild"),
            ):
                visual_studio_tool("msbuild")
            self.assertEqual(run.call_count, 1)

    def test_missing_64bit_msbuild_does_not_retry_32bit(self):
        result = subprocess.CompletedProcess([], 0, stdout="")
        with (
            patch("tooling.scripts.msbuild.subprocess.run", return_value=result) as run,
            self.assertRaisesRegex(RuntimeError, "not installed"),
        ):
            visual_studio_tool("msbuild")
        self.assertEqual(run.call_count, 1)

    @WINDOWS_POWERSHELL
    def test_build_wrapper_has_no_32bit_fallback(self):
        with build_wrapper() as wrapper:
            shell = wrapper.installation("Shell", msbuild="MSBuild.exe")
            rejected = wrapper.preview(shell=shell)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn(
                "64-bit MSBuild was not found", rejected.stdout + rejected.stderr
            )
            wrapper.installation("Shell")
            accepted = wrapper.preview(shell=shell)
            self.assertEqual(accepted.returncode, 0, accepted.stdout + accepted.stderr)
            self.assertIn(str(shell / "MSBuild/Current/Bin/amd64"), accepted.stdout)
            self.assertIn("PreferredToolArchitecture=x64", accepted.stdout)

    @WINDOWS_POWERSHELL
    def test_build_wrapper_uses_the_visual_studio_of_the_last_build(self):
        with build_wrapper() as wrapper:
            shell = wrapper.installation("Shell")
            older = wrapper.installation("Older")
            newer = wrapper.installation("Newer")
            wrapper.built_with(newer, "Debug", time=2_000_000_000)
            wrapper.built_with(older, "Release", time=1_000_000_000)
            self.assertIn(
                f"Visual Studio: {newer}".lower(),
                wrapper.preview(shell=shell).stdout.lower(),
            )

    @WINDOWS_POWERSHELL
    def test_build_wrapper_uses_the_requested_visual_studio(self):
        with build_wrapper() as wrapper:
            requested = wrapper.installation("Requested")
            last = wrapper.installation("Last")
            wrapper.built_with(last, "Debug", time=2_000_000_000)
            result = wrapper.preview("-VisualStudio", str(requested), shell=last)
            self.assertIn(f"Visual Studio: {requested} (requested)", result.stdout)

    @WINDOWS_POWERSHELL
    def test_build_wrapper_passes_more_arguments_to_msbuild(self):
        with build_wrapper() as wrapper:
            shell = wrapper.installation("Shell")
            result = wrapper.preview("-Arguments", "/t:Pack", shell=shell)
            self.assertIn("PreferredToolArchitecture=x64) /t:Pack", result.stdout)

    @WINDOWS_POWERSHELL
    def test_build_wrapper_uses_the_shell_when_the_last_one_was_removed(self):
        with build_wrapper() as wrapper:
            shell = wrapper.installation("Shell")
            wrapper.built_with(shell.with_name("Removed"), "Debug", time=2_000_000_000)
            self.assertIn(
                f"Visual Studio: {shell} (from this shell)",
                wrapper.preview(shell=shell).stdout,
            )

    @unittest.skipUnless(os.name == "nt", "Visual Studio MSBuild required")
    def test_native_default_and_guard_reject_host_overrides_without_building(self):
        project = (
            ROOT / "projects/Oxygen.Editor.Interop/src/Oxygen.Editor.Interop.vcxproj"
        )
        values, _ = query_msbuild_properties(
            project, ["PreferredToolArchitecture", "VCToolArchitecture"]
        )
        self.assertEqual(values["PreferredToolArchitecture"], "x64")
        self.assertEqual(values["VCToolArchitecture"], "Native64Bit")
        for override, code in (
            (None, None),
            ("/p:PreferredToolArchitecture=x86", "DNBUILD002"),
            ("/p:VCToolArchitecture=Native32Bit", "DNBUILD003"),
        ):
            with self.subTest(override=override):
                command = [
                    str(visual_studio_tool("msbuild")),
                    str(project),
                    "/nologo",
                    "/v:quiet",
                    "/t:ValidateDroidNetWindowsBuildTools",
                    "/p:Platform=x64",
                ]
                if override:
                    command.append(override)
                result = subprocess.run(
                    command, capture_output=True, text=True, check=False
                )
                if code:
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(code, result.stdout + result.stderr)
                else:
                    self.assertEqual(
                        result.returncode, 0, result.stdout + result.stderr
                    )


class TestFailurePropagation(unittest.TestCase):
    def run_process(
        self,
        arguments: list[str],
        timeout: float = 10,
        tier: str = "Unit",
        configuration: str = "Debug",
    ):
        with tempfile.TemporaryDirectory() as directory:
            project = Path(directory) / "Process.Tests.csproj"
            project.touch()
            values = {
                "IsTestProject": "",
                "IsTestApplication": "true",
                "EnableMSTestRunner": "true",
                "TargetDir": str(Path(sys.executable).parent),
                "TargetName": Path(sys.executable).stem,
                "DroidNetTestTier": tier,
            }
            invocation = TaskInvocation("Invoke-Tests", invoke_tests)
            config = TraversalConfig(
                start_location=Path(directory),
                tasks=[invocation],
                forwarded_arguments={
                    "timeout": timeout,
                    "configuration": configuration,
                },
                extra_arguments=arguments,
            )
            with (
                patch(
                    "tooling.scripts.traversal.tasks.invoke_tests.discover_target_frameworks",
                    return_value=["net1.0"],
                ),
                patch(
                    "tooling.scripts.traversal.tasks.invoke_tests.query_msbuild_properties",
                    return_value=(values, None),
                ),
            ):
                return TraversalRunner(TaskRegistry()).run(config)

    @unittest.skipUnless(os.name == "nt", "Windows executable runner")
    def test_nonzero_process_fails_the_traversal(self):
        result = self.run_process(["-c", "raise SystemExit(7)"])
        self.assertFalse(result.success)
        self.assertExitCode(result.failures[0].exception, 7)

    @unittest.skipUnless(os.name == "nt", "Windows executable runner")
    def test_timeout_fails_the_traversal(self):
        result = self.run_process(["-c", "import time; time.sleep(10)"], 0.1)
        self.assertFalse(result.success)
        self.assertIsInstance(result.failures[0].exception, subprocess.TimeoutExpired)

    @unittest.skipUnless(os.name == "nt", "Windows executable runner")
    def test_benchmarks_are_skipped_in_debug(self):
        result = self.run_process(["-c", "raise SystemExit(7)"], tier="Benchmarks")
        self.assertTrue(result.success)

    @unittest.skipUnless(os.name == "nt", "Windows executable runner")
    def test_benchmarks_run_in_release(self):
        result = self.run_process(
            ["-c", "raise SystemExit(7)"], tier="Benchmarks", configuration="Release"
        )
        self.assertFalse(result.success)
        self.assertExitCode(result.failures[0].exception, 7)

    def assertExitCode(self, exception: Exception, code: int) -> None:
        self.assertIsInstance(exception, subprocess.CalledProcessError)
        assert isinstance(exception, subprocess.CalledProcessError)
        self.assertEqual(exception.returncode, code)


class NewPackage(unittest.TestCase):
    def package(self, **arguments: object) -> str:
        with tempfile.TemporaryDirectory() as directory:
            project = Path(directory) / "Sample.App.csproj"
            project.touch()
            (Path(directory) / "Package.appxmanifest").touch()
            certificate = Path(directory) / "test.pfx"
            certificate.touch()
            context = TraversalContext(
                dry_run=True,
                forwarded_arguments={
                    "packagecertificatekeyfile": str(certificate),
                    **arguments,
                },
            )
            output = io.StringIO()
            with (
                patch(
                    "tooling.scripts.traversal.tasks.new_package.visual_studio_tool",
                    return_value=Path("MSBuild.exe"),
                ),
                contextlib.redirect_stdout(output),
            ):
                new_package(project, context)
            return output.getvalue()

    def test_packages_release_with_the_msix_opt_in(self):
        command = self.package()
        self.assertIn("-property:Configuration=Release", command)
        self.assertIn("-property:DroidNetMsixPackaging=true", command)

    def test_rejects_other_configurations(self):
        with self.assertRaisesRegex(ValueError, "Release builds only"):
            self.package(configuration="Debug")


@unittest.skipUnless(os.name == "nt", "Visual Studio MSBuild required")
class BuildConfiguration(unittest.TestCase):
    def evaluate(
        self,
        path: str,
        *,
        configuration: str | None = None,
        target_framework: str | None = None,
        runtime_identifier: str | None = None,
        global_properties: Mapping[str, str] | None = None,
    ) -> dict[str, str]:
        values, _ = query_msbuild_properties(
            ROOT / path,
            [
                "RunAnalyzersDuringBuild",
                "IsPackable",
                "GeneratePackageOnBuild",
                "OutputPath",
                "OutDir",
                "TargetFramework",
                "TargetFrameworks",
                "ArtifactsPivots",
                "NetTarget",
                "NetWindowsTarget",
                "PublishDir",
                "EnableMsixTooling",
                "WindowsPackageType",
            ],
            configuration=configuration,
            target_framework=target_framework,
            runtime_identifier=runtime_identifier,
            global_properties=global_properties,
        )
        return values

    def test_apps_are_unpackaged_unless_release_opts_in(self):
        for project in (
            "projects/Oxygen.Editor/src/Oxygen.Editor.App.csproj",
            "projects/Routing/Routing.Debugger/src/Routing.Debugger.csproj",
        ):
            for configuration, opt_in, packaged in (
                ("Debug", None, False),
                ("Release", None, False),
                ("Debug", {"DroidNetMsixPackaging": "true"}, False),
                ("Release", {"DroidNetMsixPackaging": "true"}, True),
            ):
                with self.subTest(
                    project=project, configuration=configuration, opt_in=opt_in
                ):
                    values = self.evaluate(
                        project, configuration=configuration, global_properties=opt_in
                    )
                    self.assertEqual(
                        values["EnableMsixTooling"].lower(), str(packaged).lower()
                    )
                    self.assertEqual(
                        values["WindowsPackageType"] == "None", not packaged
                    )

    def test_editor_is_internal_and_build_does_not_pack_or_analyze(self):
        for configuration in ("Debug", "Release"):
            values = self.evaluate(
                "projects/Oxygen.Editor/src/Oxygen.Editor.App.csproj",
                configuration=configuration,
            )
            for key in (
                "IsPackable",
                "GeneratePackageOnBuild",
                "RunAnalyzersDuringBuild",
            ):
                self.assertEqual(values[key].lower(), "false", key)
            self.assertTrue(
                Path(values["OutputPath"]).is_relative_to(ROOT / "artifacts")
            )
            self.assertTrue(
                Path(values["PublishDir"]).is_relative_to(ROOT / "artifacts")
            )
            self.assertIn("win-x64", values["ArtifactsPivots"])

    def test_reusable_library_is_packable_but_does_not_pack_on_build(self):
        values = self.evaluate("projects/Storage/src/Storage.csproj")
        self.assertEqual(values["IsPackable"].lower(), "true")
        self.assertEqual(values["GeneratePackageOnBuild"].lower(), "false")
        self.assertEqual(values["TargetFrameworks"], "")

    def test_frameworks_and_rids_have_distinct_output_directories(self):
        project = "projects/Collections/src/Collections.csproj"
        frameworks = self.evaluate(project)
        first = self.evaluate(project, target_framework=frameworks["NetTarget"])
        windows = self.evaluate(
            project, target_framework=frameworks["NetWindowsTarget"]
        )
        rid = self.evaluate(
            project,
            target_framework=frameworks["NetTarget"],
            runtime_identifier="win-x64",
        )
        self.assertEqual(
            len({first["OutputPath"], windows["OutputPath"], rid["OutputPath"]}), 3
        )

    def test_no_project_names_a_version_of_net(self):
        # tooling/msbuild/Frameworks.props is the one place that does.
        listed = subprocess.run(
            ["git", "ls-files", "*.csproj", "*.vcxproj", "*.props", "*.pubxml"],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=True,
        )
        named = [
            path
            for path in listed.stdout.splitlines()
            if path != "tooling/msbuild/Frameworks.props"
            and re.search(
                r"<TargetFrameworks?\b[^>]*>[^<]*\bnet\d",
                (ROOT / path).read_text(encoding="utf-8-sig"),
            )
        ]
        self.assertEqual(named, [])

    def test_interop_uses_the_repository_artifact_root(self):
        values = self.evaluate(
            "projects/Oxygen.Editor.Interop/src/Oxygen.Editor.Interop.vcxproj"
        )
        self.assertEqual(
            Path(values["OutDir"]),
            ROOT / f"artifacts/bin/Oxygen.Editor.Interop/Debug_{values['NetTarget']}",
        )

    def test_build_and_explicit_analysis_are_separate(self):
        parent = ROOT / "artifacts/build-streamlining"
        parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=parent) as directory:
            folder = Path(directory)
            project = folder / "BuildWorkflowProbe.csproj"
            project.write_text(
                '<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup>'
                "<TargetFramework>$(NetTarget)</TargetFramework>"
                "<EnableDefaultCompileItems>false</EnableDefaultCompileItems>"
                "</PropertyGroup><ItemGroup>"
                '<Compile Include="Probe.cs" /></ItemGroup></Project>',
                encoding="utf-8",
            )
            (folder / "Probe.cs").write_text(
                "namespace BuildWorkflow; public sealed class Probe {"
                ' private readonly string text = "x";'
                " public string Read() {"
                " if (text.Length > 0) return text; return string.Empty; } }",
                encoding="utf-8",
            )
            command = [
                str(visual_studio_tool("msbuild")),
                str(project),
                "/nologo",
                "/m",
                "/nr:false",
                "/v:minimal",
                f"/p:ArtifactsPath={folder / 'outputs'}",
            ]
            normal = subprocess.run(
                [*command, "/restore"], capture_output=True, text=True, check=True
            )
            self.assertNotRegex(normal.stdout, r"warning (IDE|SA|RCS|MA|CA)\d+")
            analyzed = subprocess.run(
                [*command, "/p:RunAnalyzersDuringBuild=true"],
                capture_output=True,
                text=True,
                check=True,
            )
            self.assertIn("IDE0009", analyzed.stdout)
            self.assertIn("IDE0011", analyzed.stdout)
            self.assertNotRegex(analyzed.stdout, r"\b(SA1101|SA1503|RCS1001|RCS1003)\b")


@unittest.skipUnless(os.name == "nt", "PowerShell SDK receipt generator")
class SdkReceiptInvalidation(unittest.TestCase):
    def test_binary_and_compile_inputs_invalidate_only_their_consumers(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for part in ("bin", "include", "lib"):
                (root / part).mkdir()
            for name in ("Oxygen.Engine.dll", "Oxygen.Engine.EditorInterface.dll"):
                (root / "bin" / name).write_bytes(b"binary-v1")
            header = root / "include/Example.h"
            header.write_bytes(b"header-v1")
            (root / "lib/Example.lib").write_bytes(b"library-v1")
            receipt, compile_input = root / "receipt.h", root / "compile.h"
            command = [
                "powershell.exe",
                "-NoProfile",
                "-File",
                str(
                    ROOT
                    / "projects/Oxygen.Editor.Interop/tools/Write-NativeSdkReceipt.ps1"
                ),
                "-SdkRoot",
                str(root),
                "-Configuration",
                "Release",
                "-OutputHeader",
                str(receipt),
                "-CompileHeader",
                str(compile_input),
            ]

            def generate():
                subprocess.run(command, capture_output=True, text=True, check=True)
                return receipt.read_bytes(), compile_input.read_bytes()

            original = generate()
            times = (receipt.stat().st_mtime_ns, compile_input.stat().st_mtime_ns)
            self.assertEqual(generate(), original)
            self.assertEqual(
                times, (receipt.stat().st_mtime_ns, compile_input.stat().st_mtime_ns)
            )
            (root / "bin/Oxygen.Engine.dll").write_bytes(b"binary-v2")
            binary_changed = generate()
            self.assertNotEqual(binary_changed[0], original[0])
            self.assertEqual(binary_changed[1], original[1])
            header.write_bytes(b"header-v2")
            header_changed = generate()
            self.assertEqual(header_changed[0], binary_changed[0])
            self.assertNotEqual(header_changed[1], binary_changed[1])
            (root / "lib/Example.lib").write_bytes(b"library-v2")
            self.assertNotEqual(generate()[1], header_changed[1])


@unittest.skipUnless(os.name == "nt", "Visual Studio solution generation")
class SolutionGeneration(unittest.TestCase):
    def test_native_tests_are_included_without_building(self):
        with tempfile.TemporaryDirectory() as directory:
            solution = Path(directory) / "Interop.sln"
            subprocess.run(
                [
                    "powershell.exe",
                    "-NoProfile",
                    "-File",
                    str(ROOT / "tooling/GenerateSolution.ps1"),
                    "-Scope",
                    str(ROOT / "projects/Oxygen.Editor.Interop"),
                    "-SolutionPath",
                    str(solution),
                ],
                cwd=directory,
                capture_output=True,
                text=True,
                check=True,
            )
            content = solution.read_text(encoding="utf-8-sig")
            self.assertIn("Oxygen.Editor.Interop.NativeTests.vcxproj", content)
            self.assertIn("Debug|x64", content)
            self.assertIn("Release|x64", content)
            self.assertNotIn("Release|ARM64", content)

    def test_default_solution_name_preserves_dots(self):
        # Directory discovery intentionally excludes ignored build outputs, so use
        # a short-lived source directory. TemporaryDirectory owns its cleanup.
        with tempfile.TemporaryDirectory(
            prefix="SolutionProbe.", dir=ROOT / "projects"
        ) as directory:
            folder = Path(directory)
            (folder / "Probe.csproj").write_text(
                '<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup>'
                "<TargetFramework>$(NetTarget)</TargetFramework></PropertyGroup></Project>",
                encoding="utf-8",
            )
            subprocess.run(
                [
                    "powershell.exe",
                    "-NoProfile",
                    "-File",
                    str(ROOT / "tooling/GenerateSolution.ps1"),
                    "-Scope",
                    str(folder),
                ],
                cwd=tempfile.gettempdir(),
                capture_output=True,
                text=True,
                check=True,
            )
            self.assertTrue((folder / (folder.name + ".sln")).is_file())

    def test_help_describes_options_and_examples(self):
        for module, expected in (
            ("get_artifacts", "--framework-all"),
            ("traverse", "--timeout"),
        ):
            output = subprocess.check_output(
                [sys.executable, "-m", "tooling.scripts." + module, "--help"],
                cwd=ROOT,
                text=True,
            )
            self.assertIn(expected, output)
            self.assertIn("Examples:", output)
        output = subprocess.check_output(
            [
                "powershell.exe",
                "-NoProfile",
                "-File",
                str(ROOT / "tooling/GenerateSolution.ps1"),
                "--help",
            ],
            text=True,
        )
        self.assertIn("NoLaunch", output)
        self.assertIn("EXAMPLE", output)


if __name__ == "__main__":
    unittest.main()
