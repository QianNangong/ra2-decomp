# SPDX-License-Identifier: MIT
"""Prepare the modern build's headers, import library and Windows resources."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys

import build_version
import fallback_artwork
import import_artwork

ROOT = Path(__file__).resolve().parents[2]
# A fresh checkout needs no private reference tree. Reuse a local pinned
# TibSun checkout when present, otherwise fetch headers under build/.
TIBSUN = ROOT / 'reference' / 'tibsun'
if not (TIBSUN / 'code' / 'always.h').is_file():
    TIBSUN = ROOT / 'build' / 'modern' / 'deps' / 'tibsun'
REVISION = 'dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4'
ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 192, 256)


def file_icon() -> import_artwork.Art:
    """Convert the rendered ICO directory into one group and its PNG resources."""
    ico = (ROOT / 'src' / 'resources' / 'factions.ico').read_bytes()
    if ico[:6] != struct.pack('<HHH', 0, 1, len(ICON_SIZES)):
        raise ValueError('Invalid factions.ico header or image count')
    group = bytearray(ico[:6])
    result = {}
    offset = 6 + 16 * len(ICON_SIZES)
    for index, size in enumerate(ICON_SIZES):
        # The ICO directory stores 256 as zero. In the resource group the
        # 32-bit file offset is replaced by a 16-bit RT_ICON ordinal.
        entry = ico[6 + 16 * index:22 + 16 * index]
        if len(entry) != 16 or entry[:8] != struct.pack('<BBBBHH', size % 256, size % 256, 0, 0, 1, 32):
            raise ValueError(f'Invalid {size}px entry in factions.ico')
        length, start = struct.unpack_from('<II', entry, 8)
        data = ico[start:start + length]
        header = b'\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR' + struct.pack('>IIBB', size, size, 8, 6)
        if start != offset or len(data) != length or not data.startswith(header):
            raise ValueError(f'Expected a {size}px RGBA PNG in factions.ico')
        image_id = 0x7000 + index
        group.extend(entry[:12] + struct.pack('<H', image_id))
        result[import_artwork.ICON, image_id] = data
        offset += length
    if offset != len(ico):
        raise ValueError('Extra bytes in factions.ico')
    result[import_artwork.GROUP_ICON, import_artwork.FILE_ICON] = bytes(group)
    return result


def artwork(game_dir: Path) -> bytes:
    """Use original artwork for each installed edition and a built-in set for any missing one."""
    def read(name, expansion):
        source = game_dir / name
        if not source.is_file():
            return fallback_artwork.artwork(expansion)
        with import_artwork.ResourceReader(source) as reader:
            return reader.artwork()

    art = import_artwork.merge(read('game.exe', False), read('gamemd.exe', True), file_icon())
    return import_artwork.resource_file(art)


def write_changed(path, content):
    if not path.exists() or path.read_bytes() != content:
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(content)


def prepare(out: Path, fetch: bool):
    if not (TIBSUN / 'code' / 'always.h').exists() and fetch:
        if not TIBSUN.exists():
            subprocess.run(['git', 'clone', '--no-checkout', '--filter=blob:none',
                            'https://github.com/OpenTS-Developers/TibSun.git', TIBSUN], check=True)
        subprocess.run(['git', '-C', TIBSUN, 'checkout', '--detach', REVISION], check=True)
    if not (TIBSUN / 'code' / 'always.h').is_file():
        raise SystemExit('Missing OpenTS headers. Run python tools/modern/prepare.py --fetch')
    if (TIBSUN / '.git').exists():
        tip = subprocess.check_output(['git', '-C', TIBSUN, 'rev-parse', 'HEAD'], text=True).strip()
        if tip != REVISION:
            raise SystemExit(f'Expected TibSun revision {REVISION}, found {tip}')
    staged = out / 'include'
    ids = Path('wolapi/wolapi_i.c')
    write_changed(staged / ids, (TIBSUN / 'code' / ids).read_bytes())
    for source in (TIBSUN / 'code').rglob('*'):
        if source.suffix.lower() not in {'.h', '.hh', '.hpp', '.inl'} or not source.is_file():
            continue
        relative = source.relative_to(TIBSUN / 'code')
        dest = staged / relative
        if (ROOT / 'include' / relative).is_file() or relative.name.lower() in {'iblockci.h', 'iblowfish.h'}:
            if dest.is_file():
                dest.unlink()
            continue
        data = source.read_bytes()
        if relative.name in {'dbgprint.h', 'vqadebug.h'}:
            # The standalone game tests provide their own diagnostic sink.
            data = data.replace(b'#ifdef _DEBUG', b'#if defined(_DEBUG) || defined(RA2_GAME_TESTS)', 1)
        if relative.as_posix() == 'int.h':
            # The out-of-class definition is a function template, not an overload per Int<N>.
            data = data.replace(
                b'friend Int<PRECISION> Generate_Prime(Straw & rng, int pbits, Int<PRECISION> const * = 0);',
                b'template<class T> friend T Generate_Prime(Straw & rng, int pbits, T const *);')
        write_changed(dest, data)
    lib = ROOT / 'tools' / 'exelink'
    sys.path.insert(0, str(lib))
    import implib
    write_changed(out / 'binkw32.lib', implib.write_library(*implib._parse_def((lib / 'binkw32.def').read_text())))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--out', type=Path, default=ROOT / 'build' / 'modern')
    parser.add_argument('--fetch', action='store_true', help='obtain the pinned OpenTS dependency')
    parser.add_argument('--game-dir', type=Path, default=ROOT / 'Command & Conquer Red Alert II')
    parser.add_argument('--version-header', type=Path, help='generated header for the Windows resource compiler')
    args = parser.parse_args()
    if args.version_header:
        try:
            parts = build_version.version_parts(build_version.commit_count())
        except ValueError as error:
            parser.error(str(error))
        print('Player version ' + '.'.join(map(str, parts)))
        write_changed(args.version_header, build_version.version_header(parts))
    prepare(args.out, args.fetch)
    write_changed(args.out / 'artwork.res', artwork(args.game_dir))
