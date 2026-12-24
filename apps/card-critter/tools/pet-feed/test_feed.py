import json
import unittest

import feed


class BuildLine(unittest.TestCase):
    def test_basic(self):
        self.assertEqual(feed.build_line("task_done"), '{"event":"task_done"}\n')

    def test_title_and_extra(self):
        o = json.loads(feed.build_line("overdue", "x", {"n": 2}))
        self.assertEqual(o, {"event": "overdue", "title": "x", "n": 2})

    def test_unknown(self):
        with self.assertRaises(ValueError):
            feed.build_line("nope")

    def test_dry_run_cli(self):
        self.assertEqual(feed.main(["serial", "blocked", "--dry-run"]), 0)


if __name__ == "__main__":
    unittest.main()
