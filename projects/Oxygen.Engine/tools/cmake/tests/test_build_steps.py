# pyright: strict
"""Step scripts run a build step's commands; nothing here is built."""

import unittest

from cmake_testing import CMAKE, NINJA_MULTI, ProjectTestCase, output, requires_cmake


@requires_cmake
class BuildStepTests(ProjectTestCase):
    temp_prefix = "oxygen step spaces "

    def configure_step(self, commands: str) -> None:
        self.project(
            f"""
oxygen_write_step_script(script NAME step {commands})
file(GENERATE OUTPUT "${{CMAKE_BINARY_DIR}}/script-$<CONFIG>.txt" CONTENT "${{script}}")
""",
            modules=("BuildSteps.cmake",),
        )
        self.configure(self.source, self.binary, NINJA_MULTI)

    def script(self, config: str) -> str:
        """The script a step of `config` runs."""
        return (self.binary / f"script-{config}.txt").read_text(encoding="utf-8")

    def test_commands_run_in_order_in_the_steps_folder(self) -> None:
        # The list expression becomes two arguments, as COMMAND_EXPAND_LISTS
        # makes it; the argument with a space stays one.
        self.configure_step("""
  COMMAND "${CMAKE_COMMAND}" -E make_directory "$<JOIN:$<1:one;two>,;>" "with space"
  COMMAND "${CMAKE_COMMAND}" -E touch "with space/$<CONFIG>.txt"
""")
        folder = self.root / "work"
        folder.mkdir()
        self.run_command([CMAKE, "-P", self.script("Release")], cwd=folder)
        self.assertEqual(sorted(path.name for path in folder.iterdir()), ["one", "two", "with space"])
        self.assertTrue((folder / "with space/Release.txt").is_file())

    def test_the_first_failure_ends_the_step_with_its_exit_code(self) -> None:
        self.write("fail.cmake", 'message("the tool\'s own words")\ncmake_language(EXIT 7)\n')
        self.configure_step("""
  COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/fail.cmake"
  COMMAND "${CMAKE_COMMAND}" -E touch reached.txt
""")
        result = self.run_command([CMAKE, "-P", self.script("Debug")], success=False)
        self.assertEqual(result.returncode, 7)
        # Only what the tool said: no command line and no CMake error.
        self.assertEqual(output(result).strip(), "the tool's own words")
        self.assertFalse((self.root / "reached.txt").exists())

    def test_a_command_that_cannot_start_is_named(self) -> None:
        self.configure_step('COMMAND "no-such-tool" argument')
        self.assert_fails_with([CMAKE, "-P", self.script("Debug")], "no-such-tool argument")

    def test_configurations_share_a_script_unless_its_commands_differ(self) -> None:
        # An output all configurations share must not be made again by each.
        self.configure_step('COMMAND "${CMAKE_COMMAND}" -E true')
        self.assertEqual(self.script("Debug"), self.script("Release"))
        self.configure_step('COMMAND "${CMAKE_COMMAND}" -E echo "$<CONFIG>"')
        self.assertNotEqual(self.script("Debug"), self.script("Release"))


if __name__ == "__main__":
    unittest.main()
