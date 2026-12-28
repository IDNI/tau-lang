"""The group check is read-only and compares the bytes that generation writes."""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


class WriterTest(unittest.TestCase):
    def test_check_leaves_files_alone_and_detects_changed_bytes(self):
        tests = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as work:
            for folder in ('oracle_common', 'second_order_oracle'):
                shutil.copytree(tests / folder, Path(work, folder))
            out = Path(work, 'repl', 'commands')
            out.mkdir(parents=True)
            file = out / 'test_repl-second_order_independent_closure.cmake'
            sibling = file.with_suffix('.cmake.new')
            sibling.write_bytes(b'other work')
            cmd = [sys.executable, '-I', '-B', str(Path(work, 'second_order_oracle', 'gen_suite.py')),
                   '--check', 'closure']
            body = (tests / 'repl' / 'commands' / file.name).read_bytes()
            for data, status in ((body, 0), (body.replace(b'\n', b'\r\n'), 1), (None, 1)):
                with self.subTest(status=status, missing=data is None):
                    if data is None:
                        file.unlink()
                    else:
                        file.write_bytes(data)
                    self.assertEqual(subprocess.run(cmd).returncode, status)
                    self.assertEqual(sibling.read_bytes(), b'other work')
                    self.assertEqual(file.read_bytes() if file.exists() else None, data)


if __name__ == '__main__':
    unittest.main()
