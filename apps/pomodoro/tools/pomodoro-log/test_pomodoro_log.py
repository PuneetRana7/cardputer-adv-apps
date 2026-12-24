import importlib.machinery, importlib.util, json, tempfile, unittest
from pathlib import Path

_p = str(Path(__file__).with_name("pomodoro-log"))
_spec = importlib.util.spec_from_loader("pomodoro_log", importlib.machinery.SourceFileLoader("pomodoro_log", _p))
pl = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(pl)


class T(unittest.TestCase):
    def test_time_line(self):
        self.assertEqual(json.loads(pl.time_line(1800000000, 180)), {"cmd": "time", "now": 1800000000, "tz": 180})

    def test_parse_event(self):
        ev = pl.parse_event('{"event":"pomodoro_done","task":"write","min":25,"today":3}')
        self.assertEqual(ev, {"task": "write", "min": 25, "today": 3})
        self.assertIsNone(pl.parse_event('{"event":"stats","today":1}'))
        self.assertIsNone(pl.parse_event("garbage"))
        self.assertIsNone(pl.parse_event("[1]"))

    def test_lines_split_across_chunks(self):
        ln = pl.Lines()
        self.assertEqual(ln.feed(b'{"a":1}\n{"b"'), ['{"a":1}'])
        self.assertEqual(ln.feed(b':2}\n\n'), ['{"b":2}'])

    def test_summary(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "log.jsonl"
            f.write_text(json.dumps({"ts": "2026-10-13T09:00:00+00:00", "task": "a", "min": 25}) + "\n"
                         + json.dumps({"ts": "2026-10-13T10:00:00+00:00", "task": "b", "min": 50}) + "\n"
                         + "broken line\n"
                         + json.dumps({"ts": "2026-10-12T10:00:00+00:00", "task": "c", "min": 25}) + "\n")
            self.assertEqual(pl.minutes_today(str(f), "2026-10-13"), (75, 2))
            self.assertEqual(pl.minutes_today(str(Path(d) / "missing"), "2026-10-13"), (0, 0))

    def test_log_record_has_event(self):
        r = json.loads(pl.log_record({"task": "x", "min": 25, "today": 1}, ts=1800000000))
        self.assertEqual((r["task"], r["min"]), ("x", 25)); self.assertIn("ts", r)


if __name__ == "__main__":
    unittest.main()
