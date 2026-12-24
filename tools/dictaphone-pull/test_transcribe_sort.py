import json
import os
import unittest

from transcribe_sort import classify

RULES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "rules.example.json")))


class ClassifyTest(unittest.TestCase):
    def test_task(self):
        self.assertEqual(classify("I need to call the dentist tomorrow", RULES), "task")

    def test_idea(self):
        self.assertEqual(classify("What if the pager showed the weather", RULES), "idea")

    def test_task_wins_over_idea(self):
        self.assertEqual(classify("idea: we must ship it", RULES), "task")

    def test_trash_short_or_blank(self):
        self.assertEqual(classify("uh okay", RULES), "trash")
        self.assertEqual(classify("[BLANK_AUDIO]", RULES), "trash")
        self.assertEqual(classify("the cat sat on the mat", RULES), "trash")


if __name__ == "__main__":
    unittest.main()
