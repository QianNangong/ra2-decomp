# SPDX-License-Identifier: MIT
"""Convert the number of commits reachable from HEAD to a Windows file version."""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def version_parts(count: int) -> tuple[int, int, int, int]:
    # Windows stores four WORDs. Keep the major version fixed, carrying
    # from the revision into the build and minor version as necessary.
    if not 0 <= count < 1 << 48:
        raise ValueError('RA2CommitCount must be between 0 and 281474976710655')
    return 1, count >> 32, (count >> 16) & 0xffff, count & 0xffff


def commit_count(override: str | None = None, root: Path = ROOT) -> int:
    if override is None:
        override = os.environ.get('RA2CommitCount')
    if override:
        if not override.isascii() or not override.isdecimal():
            raise ValueError('RA2CommitCount must be an unsigned decimal integer')
        return int(override)

    # Do not let Git walk up into an unrelated parent of an unpacked source ZIP.
    reason = 'no Git checkout at the project root'
    if (root / '.git').exists():
        def git(*args):
            return subprocess.check_output(['git', *args], cwd=root, stderr=subprocess.PIPE,
                                           text=True, encoding='ascii').strip()
        try:
            shallow = git('rev-parse', '--is-shallow-repository')
            if shallow == 'false':
                count = git('rev-list', '--count', 'HEAD')
                if count.isdecimal() and int(count) > 0:
                    return int(count)
                reason = 'Git returned an invalid commit count'
            else:
                reason = 'shallow or incomplete Git history'
        except (OSError, subprocess.CalledProcessError, UnicodeError) as exc:
            reason = f'unable to read Git history ({exc})'
    print(f'Warning: {reason}. Using version 1.0.0.0. '
          'Use a full checkout or set RA2CommitCount explicitly.', file=sys.stderr)
    return 0


def version_header(parts: tuple[int, int, int, int]) -> bytes:
    numbers = ','.join(map(str, parts))
    text = '.'.join(map(str, parts))
    return (f'#define RA2_VERSION_NUMBERS {numbers}\n'
            f'#define RA2_VERSION_TEXT "{text}\\0"\n').encode('ascii')
