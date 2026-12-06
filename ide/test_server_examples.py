"""The Explorer: the demo scripts of Examples, listed and served by name, and
the templates.

Run from the repository root:

    python -m unittest -v ide.test_server_examples
"""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from starlette.testclient import TestClient

from ide import server


class ExamplesTests(unittest.TestCase):

    def setUp(self):
        self.client = TestClient(server.app, base_url="http://127.0.0.1:8080")

    def test_a_demos_folder_is_listed_and_served(self):
        root = Path(tempfile.mkdtemp(prefix="tau-ide-demos-"))
        demos = root / "demos"
        (demos / "sub").mkdir(parents=True)
        (demos / "b.tau").write_text("sat T.\n")
        (demos / "a.tau").write_text("# a demo\nF.\n")
        (demos / "README.md").write_text("not a demo")
        (demos / "sub" / "c.tau").write_text("T.")
        with patch.object(server, "REPO_ROOT", root), \
                patch.object(server, "DEMOS_DIR", demos):
            listed = self.client.get("/api/examples").json()["examples"]
            self.assertEqual(listed, [{"name": "a.tau", "path": "demos/a.tau"},
                                      {"name": "b.tau", "path": "demos/b.tau"}])
            a = self.client.get("/api/examples/a.tau")
            self.assertEqual(a.json(), {"name": "a.tau", "content": "# a demo\nF.\n"})
            for name in ("README.md", "c.tau", "sub%2Fc.tau", "..%2Fdemos%2Fa.tau",
                         "nope.tau"):
                with self.subTest(name=name):
                    self.assertEqual(
                        self.client.get(f"/api/examples/{name}").status_code, 404)

    def test_the_templates_are_served(self):
        # test_examples.py runs each of them through tau
        self.assertEqual(self.client.get("/api/templates").json(),
                         {"templates": server.TEMPLATES})

    def test_the_repository_demos_are_listed(self):
        names = [e["name"] for e in self.client.get("/api/examples").json()["examples"]]
        self.assertEqual(names, sorted(p.name for p in server.DEMOS_DIR.glob("*.tau")))
        self.assertTrue(names)


if __name__ == "__main__":
    unittest.main()
