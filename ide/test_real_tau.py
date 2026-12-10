"""The IDE against the tau binary it finds.

Run from the repository root:

    python -m unittest -v ide.test_real_tau

The tests run the binary find_tau_binary finds (a build under build/, else a
tau on PATH) and are skipped when there is none.
"""
from __future__ import annotations

import re
import unittest

from ide import grammar, server

TAU = server.find_tau_binary()


@unittest.skipUnless(TAU, "no tau binary found")
class RealTauTests(unittest.IsolatedAsyncioTestCase):

    async def test_a_command_writes_its_result_and_nothing_on_stderr(self):
        r = await server._run_command(TAU, "sat T.", {}, timeout=60)
        self.assertEqual((r.returncode, r.stdout.strip(), r.stderr), (0, "%1: T", ""))

    async def test_every_command_the_repl_help_lists_is_known(self):
        r = await server._run_command(TAU, "help.", {}, timeout=60)
        listed = set()
        for line in r.stdout.splitlines():
            m = re.match(r"^  (\S.*?)\s{2,}\S", line)
            if m:
                listed.update(part.split()[0]
                              for part in re.split(r",\s*|\s+or\s+", m.group(1)))
        known = {a for p in grammar.get_grammar().cli_productions for a in p["aliases"]}
        self.assertGreater(len(listed), 30)
        self.assertEqual(listed - known, set())


if __name__ == "__main__":
    unittest.main()
