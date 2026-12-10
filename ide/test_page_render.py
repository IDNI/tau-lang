"""The HTML ide.js writes into the page, under node (test_page_render.js).

Run from the repository root:

    python -m unittest -v ide.test_page_render

It is skipped when node is not installed.
"""
from __future__ import annotations

import shutil
import subprocess
import unittest
from pathlib import Path

NODE = shutil.which("node")


@unittest.skipUnless(NODE, "node is not installed")
class PageRenderTests(unittest.TestCase):

    def test_page_render(self):
        script = Path(__file__).with_suffix(".js")
        run = subprocess.run([NODE, str(script)], capture_output=True,
                             text=True, timeout=60)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
