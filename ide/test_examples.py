"""Every example the IDE shows runs: the ```tau blocks of the help, the
templates of the Explorer and the worked examples of the LLM prompt.

Run from the repository root:

    python -m unittest -v ide.test_examples

An example runs as REPL input, as Ctrl+Enter sends it, through the tau binary
find_tau_binary finds; one that defines streams and states a formula over
them also runs as a specification file, as Run runs it. The runs are skipped
when there is no binary.
"""
from __future__ import annotations

import os
import re
import subprocess
import tempfile
import unittest

from ide import llm, server

TAU = server.find_tau_binary()


def examples() -> list[tuple[str, str]]:
    """(where, code) of every example."""
    found = []
    for name, topic in server.get_help_content()["topics"].items():
        for n, code in enumerate(re.findall(r"```tau\n(.*?)```", topic["content"], re.S), 1):
            found.append((f"help {name} #{n}", code))
    found += [(f"template {t['name']}", t["content"]) for t in server.TEMPLATES]
    found += [(f"LLM example {title}", code) for title, code in llm.PROMPT_EXAMPLES]
    return found


def is_specification(code: str) -> bool:
    """Whether @p code defines a stream and states a formula over streams."""
    lines = [line.split("#", 1)[0] for line in code.splitlines()]
    return (any(re.search(r":=\s*(in|out)\b", line) for line in lines)
            and any("[" in line and ":=" not in line for line in lines))


def _run(args: list[str]) -> subprocess.CompletedProcess:
    return subprocess.run([TAU, *args, *server.TAU_OUTPUT_OPTIONS, "--quit"],
                          stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, timeout=120)


class ExamplesListTests(unittest.TestCase):

    def test_the_examples_are_found(self):
        where = [w for w, _ in examples()]
        self.assertGreater(len([w for w in where if w.startswith("help ")]), 10)
        self.assertEqual(len([w for w in where if w.startswith("template ")]),
                         len(server.TEMPLATES))
        self.assertEqual(len([w for w in where if w.startswith("LLM ")]),
                         len(llm.PROMPT_EXAMPLES))
        prompt = llm.build_system_prompt()
        for _, code in llm.PROMPT_EXAMPLES:
            self.assertIn(code.splitlines()[-1], prompt)


@unittest.skipUnless(TAU, "no tau binary found")
class ExamplesRunTests(unittest.TestCase):

    def test_every_example_runs(self):
        for where, code in examples():
            with self.subTest(example=where):
                r = _run(["--error-quits", "--evaluate", code])
                self.assertEqual(r.returncode, 0, f"{code}\n{r.stdout}{r.stderr}")
                if not is_specification(code):
                    continue
                with tempfile.NamedTemporaryFile("w", suffix=".tau",
                                                 delete=False) as f:
                    f.write(code)
                try:
                    r = _run([f.name])
                finally:
                    os.unlink(f.name)
                self.assertEqual(r.returncode, 0, f"{code}\n{r.stdout}{r.stderr}")


if __name__ == "__main__":
    unittest.main()
