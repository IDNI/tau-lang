"""The REPL socket (/ws/repl): the REPL's arguments, an interrupt, and the
session once its REPL has exited.

Run from the repository root:

    python -m unittest -v ide.test_server_repl

A fake tau (a small python script) stands in for the binary, so no build is
needed: its banner names its arguments, it answers each command with `%1: T`,
exits at `quit.` and on SIGINT and closes its input at `close-input.`. The test
talks to the app over ASGI directly, so that a message that never comes
fails the test instead of blocking it.
"""
from __future__ import annotations

import asyncio
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from ide import server


class ReplSocketTests(unittest.IsolatedAsyncioTestCase):

    async def asyncSetUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix="tau-ide-test-"))
        fake = self.dir / "tau"
        fake.write_text(
            f"#!{sys.executable}\n"
            "import signal, sys\n"
            "def interrupted(*_):\n"
            "    print('SIGINT', flush=True); sys.exit(130)\n"
            "signal.signal(signal.SIGINT, interrupted)\n"
            "print('Tau banner, args:', ' '.join(sys.argv[1:]))\n"
            "sys.stdout.write('tau> '); sys.stdout.flush()\n"
            "import os, time\n"
            "for line in sys.stdin:\n"
            "    if line.strip() in ('q', 'q.', 'quit', 'quit.'):\n"
            "        sys.exit(0)\n"
            "    if line.strip() == 'close-input.':\n"
            "        os.close(0); print('input closed', flush=True)\n"
            "        time.sleep(3); sys.exit(0)\n"
            "    sys.stdout.write(line + '%1: T\\ntau> '); sys.stdout.flush()\n")
        fake.chmod(0o755)
        binary = patch.object(server, "get_tau_binary", return_value=str(fake))
        binary.start()
        self.addCleanup(binary.stop)
        self.to_app: asyncio.Queue = asyncio.Queue()
        self.from_app: asyncio.Queue = asyncio.Queue()
        scope = {
            "type": "websocket", "asgi": {"version": "3.0"},
            "scheme": "ws", "path": "/ws/repl", "raw_path": b"/ws/repl",
            "root_path": "", "query_string": b"",
            "headers": [(b"host", b"127.0.0.1:8080")],
            "server": ("127.0.0.1", 8080), "client": ("127.0.0.1", 50000),
            "subprotocols": [],
        }
        await self.to_app.put({"type": "websocket.connect"})
        self.app = asyncio.create_task(
            server.app(scope, self.to_app.get, self.from_app.put))
        self.addAsyncCleanup(self._disconnect)
        self.assertEqual((await self._next())["type"], "websocket.accept")

    async def _disconnect(self):
        if not self.app.done():
            await self.to_app.put({"type": "websocket.disconnect", "code": 1000})
            await asyncio.wait_for(self.app, 10)

    async def _next(self) -> dict:
        """The app's next ASGI message; an error of the app is raised."""
        get = asyncio.ensure_future(self.from_app.get())
        done, _ = await asyncio.wait({get, self.app}, timeout=5,
                                     return_when=asyncio.FIRST_COMPLETED)
        if get in done:
            return get.result()
        get.cancel()
        if self.app in done:
            self.app.result()  # raises what ended the app
            self.fail("the app ended without a message")
        self.fail("no message from the app within 5 seconds")

    async def _send(self, cmd: str):
        await self.to_app.put({"type": "websocket.receive",
                               "text": json.dumps({"type": "command", "data": cmd})})

    async def _until(self, kind: str, text: str = "") -> str:
        """The output up to a message of type `kind` holding `text`."""
        out = ""
        while True:
            m = await self._next()
            self.assertEqual(m["type"], "websocket.send", m)
            d = json.loads(m["text"])
            out += d["data"]
            if d["type"] == kind and text in out:
                return out

    async def test_the_repl_prints_no_timing_report(self):
        banner = await self._until("output", "tau> ")
        self.assertIn("args: --color false --benchmarks false", banner)

    async def test_an_interrupt_signals_the_repl(self):
        # Ctrl+C in the pane: tau ends on SIGINT, and so does the session
        await self._until("output", "tau> ")
        await self.to_app.put({"type": "websocket.receive",
                               "text": json.dumps({"type": "interrupt"})})
        await self._until("output", "SIGINT")
        await self._until("exit")
        m = await self._next()
        self.assertEqual(m["type"], "websocket.close", m)

    async def test_quit_ends_the_session(self):
        # the REPL exits at quit: the server says so and closes the socket
        # normally, so no later command goes to a REPL that is gone
        await self._send("T.")
        await self._until("output", "%1: T")
        await self._send("quit.")
        await self._until("exit")
        m = await self._next()
        self.assertEqual(m["type"], "websocket.close", m)
        self.assertEqual(m.get("code", 1000), 1000)
        await asyncio.wait_for(self.app, 10)
        self.app.result()

    async def test_a_command_the_repl_cannot_take_is_refused(self):
        # the REPL has closed its input but not exited yet: the command is
        # not run, the server says so and closes the socket normally
        await self._send("close-input.")
        await self._until("output", "input closed")
        await self._send("F.")
        while True:
            m = await self._next()
            self.assertEqual(m["type"], "websocket.send", m)
            d = json.loads(m["text"])
            if d["type"] == "error":
                break
            self.assertEqual(d["type"], "output", d)
        self.assertIn("not run", d["data"])
        m = await self._next()
        self.assertEqual(m["type"], "websocket.close", m)
        self.assertEqual(m.get("code", 1000), 1000)

    async def test_the_client_leaving_ends_the_session(self):
        await self._send("T.")
        await self._until("output", "%1: T")
        await self.to_app.put({"type": "websocket.disconnect", "code": 1001})
        await asyncio.wait_for(self.app, 10)
        self.app.result()  # no error on the way out
        self.assertTrue(self.from_app.empty())


if __name__ == "__main__":
    unittest.main()
