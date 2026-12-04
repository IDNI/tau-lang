"""The IDE against the tau binary it finds.

Run from the repository root:

    python -m unittest -v ide.test_real_tau

The tests run the binary find_tau_binary finds (a build under build/, else a
tau on PATH) and are skipped when there is none.
"""
from __future__ import annotations

import unittest

from ide import server

TAU = server.find_tau_binary()


@unittest.skipUnless(TAU, "no tau binary found")
class RealTauTests(unittest.IsolatedAsyncioTestCase):

    async def test_a_command_writes_its_result_and_nothing_on_stderr(self):
        r = await server._run_command(TAU, "sat T.", {}, timeout=60)
        self.assertEqual((r.returncode, r.stdout.strip(), r.stderr), (0, "%1: T", ""))


if __name__ == "__main__":
    unittest.main()
