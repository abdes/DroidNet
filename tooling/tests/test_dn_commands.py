"""Verify what commands select, and what an agent's line refuses."""

import unittest
from pathlib import Path

from dn import agent, branch, toolchain
from dn.commands import Language, split
from dn.projects import Kind, Project, containing, home_of, tests_of
from dn.session import CannotStartError
from dn.toolchain import VisualStudio

COMMUNITY = VisualStudio(Path("C:/VS/Community"), "18.13")
INSIDERS = VisualStudio(Path("C:/VS/Insiders"), "18.14")
STUDIOS = [COMMUNITY, INSIDERS]
HOME = Path("C:/repository")


def project(title, folder, kind=Kind.LIBRARY):
    path = HOME / "projects" / folder / f"{title}.csproj"
    return Project(title, folder, path, kind)


PROJECTS = [
    project("Docking", "Docking/src"),
    project("Docking.Demo", "Docking/samples/DemoApp", Kind.PROGRAM),
    project("Docking.Tests", "Docking/tests/Unit", Kind.TEST),
    project("Docking.UI.Tests", "Docking/tests/UI", Kind.TEST),
    project("Editor", "Editor/src", Kind.PROGRAM),
    project("Editor.Assets", "Editor.Assets/src"),
    project("Editor.Assets.Benchmarks.Tests", "Editor.Assets/bench", Kind.BENCHMARK),
    project("Editor.Shell", "Editor.Shell/src"),
    project("Managed.Assets", "Managed.Assets/src"),
]


class Toolchain(unittest.TestCase):
    def test_the_last_build_comes_before_the_shell(self):
        shell = {"VSINSTALLDIR": "C:/VS/Insiders/"}
        last = str(COMMUNITY.path)
        self.assertEqual(COMMUNITY, toolchain.decide(STUDIOS, last, shell))
        self.assertEqual(INSIDERS, toolchain.decide(STUDIOS, None, shell))

    def test_without_either_the_person_chooses(self):
        self.assertIsNone(toolchain.decide(STUDIOS, None, {}))

    def test_another_one_is_never_taken_silently(self):
        shell = {"VSINSTALLDIR": "C:/VS/Insiders"}
        self.assertIsNone(toolchain.decide(STUDIOS, "C:/VS/Removed", shell))


class Lines(unittest.TestCase):
    def setUp(self):
        self.language = Language(PROJECTS, HOME, ["Community", "Insiders"])

    def names(self, line):
        return [name for _, name in self.language.resolve(line)]

    def test_each_word_gets_its_full_name(self):
        self.assertEqual(["build", "editor.shell"], self.names("bui esh"))

    def test_a_word_that_fits_nothing_has_no_name(self):
        self.assertEqual(["build", None], self.names("build xyzzy"))

    def test_special_characters_mean_themselves(self):
        value = 'A=1;2,$x&"b c"\\'
        line = f"build docking --property {value}"
        self.assertEqual(["build", "docking", "--property", value], self.names(line))

    def test_quotes_keep_words_together(self):
        words = [word.text for word in split('test "a b" c')]
        self.assertEqual(["test", "a b", "c"], words)

    def test_only_programs_can_be_run(self):
        offered = {choice.text for choice in self.language.choices(["run"], "")}
        self.assertLessEqual({"editor", "docking.demo"}, offered)
        self.assertNotIn("docking", offered)

    def test_benchmarks_appear_only_when_asked_for(self):
        def offered(word):
            choices = self.language.choices(["build"], word)
            return "editor.assets.benchmarks.tests" in {c.text for c in choices}

        self.assertFalse(offered("assets"))
        self.assertTrue(offered("bench"))


class Branch(unittest.TestCase):
    def test_each_kind_of_change_is_counted_once(self):
        lines = [
            "# branch.oid 0123456789abcdef",
            "# branch.head feature/dock",
            "# branch.ab +2 -1",
            "1 .M N... 100644 100644 100644 a a one.cs",
            "1 MM N... 100644 100644 100644 a a two.cs",
            "1 A. N... 000000 100644 100644 a a three.cs",
            "1 .D N... 100644 100644 000000 a a four.cs",
            "? five.cs",
        ]
        self.assertEqual(("feature/dock", "↑2 ↓1 +1 ~2 -1 ?1"), branch.summarize(lines))

    def test_without_a_branch_the_commit_is_shown(self):
        lines = ["# branch.oid 0123456789abcdef", "# branch.head (detached)"]
        self.assertEqual(("01234567", ""), branch.summarize(lines))


class Files(unittest.TestCase):
    def test_an_edited_file_belongs_to_the_nearest_project(self):
        files = ["projects/Docking/src/Views/Dock.cs", "Common.props"]
        found = containing(PROJECTS, HOME, files)
        self.assertEqual(["docking"], [each.name for each in found])

    def test_the_tests_of_a_project_are_in_its_folder(self):
        found = tests_of(PROJECTS, [PROJECTS[0]])
        names = [each.name for each in found]
        self.assertEqual(["docking.tests", "docking.ui.tests"], names)

    def test_a_folder_inside_a_project_opens_the_whole_project(self):
        docking = HOME / "projects/Docking"
        self.assertEqual(docking, home_of(PROJECTS, docking / "src/Views"))
        self.assertEqual(docking, home_of(PROJECTS, docking))
        self.assertEqual(HOME / "projects", home_of(PROJECTS, HOME / "projects"))
        self.assertIsNone(home_of(PROJECTS, Path("D:/elsewhere")))


class Agent(unittest.TestCase):
    def test_a_clear_name_gets_its_full_name(self):
        line = "test shell --build --only Pin"
        self.assertEqual(
            ["test", "editor.shell", "--build", "--only", "Pin"],
            agent.approve(PROJECTS, line.split()),
        )

    def test_it_cannot_do_more_than_a_small_build(self):
        for line in (
            "build all",
            "build tests",
            "build docking --clean",
            "build docking --aot",
            "build docking --vs insiders",
            "build docking debug",
            "build docking --property A=1",
            "build docking -- /t:Rebuild",
            "build",
            "test all",
            "test docking --with-ui",
            "test docking.ui.tests",
            "test benchmarks",
            "run editor",
            "open editor",
            "use debug",
            "build assets",
            "build nothing-like-it",
        ):
            with self.subTest(line), self.assertRaises(CannotStartError):
                agent.approve(PROJECTS, line.split())


if __name__ == "__main__":
    unittest.main()
