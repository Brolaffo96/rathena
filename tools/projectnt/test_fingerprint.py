"""Confronto diretto con Git, senza conversioni di PowerShell."""
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch
import io
from contextlib import redirect_stdout

sys.dont_write_bytecode = True
import fingerprint


class FingerprintTest(unittest.TestCase):
    def test_binary_bytes_on_clean_checkout(self):
        payload = b"line 1\r\nline 2\n\x00\xff"
        expected = subprocess.check_output(["git", "hash-object", "--stdin"], input=payload)
        emit = [sys.executable, "-c", f"import sys; sys.stdout.buffer.write({payload!r})"]
        with patch.object(fingerprint, "DIFF_ARGS", emit), redirect_stdout(io.StringIO()) as out:
            self.assertEqual(fingerprint.main([]), 0)
        self.assertEqual(out.getvalue().strip(), expected.decode().strip())

    def test_raw_diff(self):
        root = Path(__file__).resolve().parents[2]
        diff = subprocess.check_output([
            "git", "diff", "--binary", "--full-index", "--no-ext-diff", "--no-textconv", "HEAD"
        ], cwd=root)
        expected = subprocess.check_output(
            ["git", "hash-object", "--stdin"], input=diff, cwd=root
        ).decode().strip()
        cmd = [sys.executable, Path(__file__).with_name("fingerprint.py"), root]
        self.assertEqual(subprocess.check_output(cmd, text=True).strip(), expected)
        mismatch = subprocess.run([*cmd, "--expect", "0" * len(expected)], capture_output=True)
        self.assertEqual(mismatch.returncode, 1)


if __name__ == "__main__":
    unittest.main()
