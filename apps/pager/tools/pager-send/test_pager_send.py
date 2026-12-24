import importlib.machinery, importlib.util, json, threading, unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

_p = str(Path(__file__).with_name("pager-send"))
_spec = importlib.util.spec_from_loader("pager_send", importlib.machinery.SourceFileLoader("pager_send", _p))
ps = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(ps)


class Payload(unittest.TestCase):
    def test_basic(self):
        p = ps.build_payload("Build", "ok", "high", "ci", "rise", now=1800000000, tz_min=180)
        self.assertEqual(p, {"from": "ci", "title": "Build", "body": "ok", "priority": "high", "now": 1800000000, "tz": 180, "tune": "rise"})

    def test_clip_and_collapse(self):
        p = ps.build_payload("x" * 100, "a\n\nb   c", now=1800000000, tz_min=0)
        self.assertEqual(len(p["title"]), 39); self.assertTrue(p["title"].endswith("~"))
        self.assertEqual(p["body"], "a b c")

    def test_bad_priority_and_empty(self):
        with self.assertRaises(ValueError): ps.build_payload("t", priority="loud")
        with self.assertRaises(ValueError): ps.build_payload("", "  ")

    def test_chunks(self):
        line = json.dumps(ps.build_payload("t", "b" * 90, now=1800000000, tz_min=0))
        parts = ps.chunks(line)
        self.assertTrue(all(len(c) <= 20 for c in parts))
        self.assertEqual(b"".join(parts), (line + "\n").encode())


class Http(unittest.TestCase):
    def test_post_with_token(self):
        seen = {}

        class H(BaseHTTPRequestHandler):
            def do_POST(self):
                seen["tok"] = self.headers.get("X-Token"); seen["path"] = self.path
                seen["body"] = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                ok = seen["tok"] == "s3"
                self.send_response(200 if ok else 401); self.end_headers()
                self.wfile.write(json.dumps({"ok": ok}).encode())

            def log_message(self, *a): pass

        srv = HTTPServer(("127.0.0.1", 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{srv.server_port}"
        r = ps.send_http(url, "s3", ps.build_payload("t", "b", now=1800000000, tz_min=0))
        self.assertTrue(r["ok"]); self.assertEqual(seen["path"], "/pager"); self.assertEqual(seen["body"]["title"], "t")
        self.assertFalse(ps.send_http(url, "wrong", {"title": "t"})["ok"])
        self.assertEqual(ps.main(["--title", "t", "--via", "http", "--url", url, "--token", "s3", "--quiet"]), 0)
        self.assertEqual(ps.main(["--title", "t", "--via", "http", "--url", url, "--token", "no", "--quiet"]), 1)
        srv.shutdown()

    def test_unreachable_is_nonzero(self):
        self.assertEqual(ps.main(["--title", "t", "--via", "http", "--url", "http://127.0.0.1:9", "--token", "x", "--quiet"]), 1)


if __name__ == "__main__":
    unittest.main()
