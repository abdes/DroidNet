"""Verify how names are ranked from the letters typed for them."""

import unittest

from dn import fuzzy

NAMES = [
    "Aura.Docking",
    "Docking",
    "Docking.Demo",
    "Docking.Tests",
    "Editor.Assets",
    "Editor.ContentPipeline",
    "Editor.SceneInspector",
    "Editor.Schemas",
    "Editor.Shell",
    "Editor.Shell.Unit.Tests",
]


class Fuzzy(unittest.TestCase):
    def test_the_best_match_comes_first(self):
        for query, best in {
            "dock": "Docking",
            "dockt": "Docking.Tests",
            "adock": "Aura.Docking",
            "esh": "Editor.Shell",
            "sins": "Editor.SceneInspector",
            "cpip": "Editor.ContentPipeline",
        }.items():
            with self.subTest(query):
                self.assertEqual(best, fuzzy.rank(query, NAMES, str)[0][0])

    def test_letters_match_in_their_order_only(self):
        self.assertIsNone(fuzzy.match("kcod", "Docking"))
        self.assertIsNone(fuzzy.match("dockingx", "Docking"))

    def test_the_matched_letters_are_the_starts_of_words(self):
        found = fuzzy.match("esh", "Editor.Shell")
        assert found
        self.assertEqual((0, 7, 8), found.positions)

    def test_an_exact_name_is_the_best_match(self):
        ranked = fuzzy.rank("shell", ["Shell.Shell", "Shell"], str)
        self.assertEqual("Shell", ranked[0][0])

    def test_a_cost_makes_a_match_worse(self):
        ranked = fuzzy.rank("ab", ["a.b", "a.b.c"], str, lambda x: 9 * (len(x) == 3))
        self.assertEqual("a.b.c", ranked[0][0])


if __name__ == "__main__":
    unittest.main()
