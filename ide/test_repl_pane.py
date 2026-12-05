"""The REPL pane's session in ide.js, under node (test_repl_pane.js).

Run from the repository root:

    python -m unittest -v ide.test_repl_pane

It is skipped when node is not installed.
"""
from __future__ import annotations

import shutil
import subprocess
import unittest
from pathlib import Path

NODE = shutil.which("node")


@unittest.skipUnless(NODE, "node is not installed")
class ReplPaneTests(unittest.TestCase):

    def test_repl_pane(self):
        script = Path(__file__).with_suffix(".js")
        run = subprocess.run([NODE, str(script)], capture_output=True,
                             text=True, timeout=60)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
