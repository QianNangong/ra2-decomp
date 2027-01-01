# SPDX-License-Identifier: MIT
"""Test Git history selection, version carry and the generated RC header."""
from contextlib import redirect_stderr
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'modern'))
from build_version import commit_count, version_header, version_parts
from prepare import write_changed


class BuildVersion(unittest.TestCase):
    def test_windows_words(self):
        for count, expected in (
            (0, (1, 0, 0, 0)), (4164, (1, 0, 0, 4164)),
            (65535, (1, 0, 0, 65535)), (65536, (1, 0, 1, 0)),
            (2**32 + 65538, (1, 1, 1, 2)), (2**48 - 1, (1, 65535, 65535, 65535)),
        ):
            self.assertEqual(version_parts(count), expected)
        for value in (-1, 2**48):
            with self.assertRaises(ValueError):
                version_parts(value)

    def test_worktree_counts_head_without_incrementing(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / '.git').touch()  # A worktree can have a .git file.
            with patch('subprocess.check_output', side_effect=['false\n', '4164\n']) as git:
                self.assertEqual(commit_count('', root), 4164)
            self.assertEqual(git.call_args.args[0], ['git', 'rev-list', '--count', 'HEAD'])
            self.assertEqual(git.call_args.kwargs['cwd'], root)

    def test_no_partial_or_parent_history(self):
        with tempfile.TemporaryDirectory() as folder, redirect_stderr(io.StringIO()) as warnings:
            root = Path(folder)
            with patch('subprocess.check_output') as git:
                self.assertEqual(commit_count('', root), 0)
                git.assert_not_called()
            (root / '.git').mkdir()
            with patch('subprocess.check_output', return_value='true\n') as git:
                self.assertEqual(commit_count('', root), 0)
                git.assert_called_once()
            for error in (FileNotFoundError(), subprocess.CalledProcessError(128, ['git'])):
                with patch('subprocess.check_output', side_effect=error):
                    self.assertEqual(commit_count('', root), 0)
            self.assertEqual(warnings.getvalue().count('1.0.0.0'), 4)

    def test_explicit_count(self):
        with patch.dict(os.environ, {'RA2CommitCount': '65536'}), patch('subprocess.check_output') as git:
            self.assertEqual(commit_count(), 65536)
            self.assertEqual(commit_count('0'), 0)
            for value in ('-1', '+3', '1.0.2.3', '12x'):
                with self.assertRaises(ValueError):
                    commit_count(value)
            git.assert_not_called()

    def test_header_only_changes_with_version(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'obj' / 'ra2_build_version.h'
            header = version_header(version_parts(65536))
            write_changed(path, header)
            self.assertIn(b'RA2_VERSION_NUMBERS 1,0,1,0', path.read_bytes())
            self.assertIn(b'RA2_VERSION_TEXT "1.0.1.0\\0"', path.read_bytes())
            os.utime(path, (1234567890, 1234567890))
            before = path.stat().st_mtime_ns
            write_changed(path, header)
            self.assertEqual(path.stat().st_mtime_ns, before)
            write_changed(path, version_header(version_parts(65537)))
            self.assertIn(b'RA2_VERSION_TEXT "1.0.1.1\\0"', path.read_bytes())


if __name__ == '__main__':
    unittest.main()
