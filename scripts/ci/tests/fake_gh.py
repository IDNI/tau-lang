"""A fake `gh` for the tests of the scripts in scripts/ci that call GitHub.

It answers each call from a table of (pattern, status, output): the first
pattern, a bash glob, that matches the call's arguments joined by spaces
prints its output and exits with its status. A call that matches no pattern
fails. Every call is logged. The tests load this file by path, since
`python3 -I` puts no folder of theirs on sys.path.
"""

import os
from pathlib import Path

GH = r"""#!/bin/bash
printf '%s\n' "$*" >> "$FAKE_GH_LOG"
while IFS=$'\t' read -r pattern status output; do
	# unquoted, so the pattern matches as a glob
	if [[ "$*" == $pattern ]]; then
		[ -z "$output" ] || printf '%s\n' "$output"
		exit "$status"
	fi
done < "$FAKE_GH_TABLE"
echo "fake gh: no answer for: $*" >&2
exit 1
"""


class FakeGh:
    def __init__(self, folder: Path):
        self.bin = folder / "fake-bin"
        self.bin.mkdir()
        self.table = folder / "fake-gh-table"
        self.log = folder / "fake-gh-log"
        self.table.write_text("")
        self.log.write_text("")
        self.command("gh", GH)

    def command(self, name: str, text: str):
        """Puts another fake command beside gh."""
        path = self.bin / name
        path.write_text(text)
        path.chmod(0o755)

    def answer(self, pattern: str, output: str = "", status: int = 0):
        assert "\t" not in pattern + output and "\n" not in output
        with self.table.open("a") as f:
            f.write(f"{pattern}\t{status}\t{output}\n")

    def calls(self) -> list:
        return self.log.read_text().splitlines()

    def env(self, **extra) -> dict:
        env = dict(os.environ)
        env["PATH"] = f"{self.bin}{os.pathsep}{env.get('PATH', '')}"
        env["FAKE_GH_TABLE"] = str(self.table)
        env["FAKE_GH_LOG"] = str(self.log)
        env.update(extra)
        return env
