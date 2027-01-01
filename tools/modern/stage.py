# SPDX-License-Identifier: MIT
"""Copy the player's data into an isolated build. Do not copy executables, old saves or wrappers."""
import argparse
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[2]
FILES = {'ra2.ini', 'keyboard.ini', 'keyboardmd.ini', 'ra2md.ini', 'ra2md.lcf', 'ra2.lcf', 'ra2.tlb', 'binkw32.dll'}
EXTENSIONS = {'.mix', '.mmx', '.yro', '.dsk', '.016', '.256', '.csf', '.yrm', '.mpr'}


def expansion(item: Path) -> bool:
    name = item.name.lower()
    return (item.suffix.lower() in {'.yro', '.yrm'} or name == 'yr1.dsk'
            or name in {'keyboardmd.ini', 'ra2md.ini', 'ra2md.lcf', 'ra2md.csf'}
            or (item.suffix.lower() == '.mix' and 'md' in item.stem.lower()))


def stage(game_dir: Path, configuration: str, *, ra2_only=False):
    output = ROOT / 'build' / 'modern' / configuration
    if output.resolve() == game_dir.resolve():
        raise SystemExit("The input and output folders must be different")
    if not any((game_dir / name).is_file() for name in ('gamemd.exe', 'game.exe')):
        raise SystemExit(f'Expected a Red Alert 2 or Yuri’s Revenge installation in {game_dir}')
    output.mkdir(parents=True, exist_ok=True)
    for item in game_dir.iterdir():
        if not item.is_file() or item.is_symlink():
            continue
        if item.suffix.lower() not in EXTENSIONS and item.name.lower() not in FILES:
            continue
        if ra2_only and expansion(item):
            continue
        dest = output / item.name
        if dest.exists() and (dest.suffix.lower() == '.ini' or
                              (item.stat().st_size, item.stat().st_mtime_ns) ==
                              (dest.stat().st_size, dest.stat().st_mtime_ns)):
            continue
        shutil.copy2(item, dest)
    if ra2_only and any(expansion(item) for item in output.iterdir() if item.is_file()):
        raise ValueError('RA2-only test requires a directory without expansion files')
    print(f'Game data staged at {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--game-dir', type=Path, default=ROOT / 'Command & Conquer Red Alert II')
    parser.add_argument('--configuration', choices=['Debug', 'Release', 'Smoke'], default='Release')
    args = parser.parse_args()
    stage(args.game_dir, args.configuration)
