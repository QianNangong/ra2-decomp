# SPDX-License-Identifier: MIT
"""Stage only missing OpenTS headers. The local Yuri's Revenge headers take priority."""
import argparse
import csv
import ctypes
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
TIBSUN = ROOT / 'reference' / 'tibsun'
REVISION = 'dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4'


def artwork(exe: Path) -> bytes:
    """Read icon and cursor resources from the player's copy without loading executable code."""
    data = bytearray(struct.pack('<IIHHHH16x', 0, 32, 0xffff, 0, 0xffff, 0))
    if not exe.is_file():
        return data
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    ptr, word = ctypes.c_void_p, ctypes.c_uint32
    for name, result, args in [
        ('LoadLibraryExW', ptr, [ctypes.c_wchar_p, ptr, word]),
        ('FreeLibrary', word, [ptr]), ('FindResourceW', ptr, [ptr, ptr, ptr]),
        ('LoadResource', ptr, [ptr, ptr]), ('LockResource', ptr, [ptr]),
        ('SizeofResource', word, [ptr, ptr])
    ]:
        fn = getattr(kernel, name)
        fn.argtypes, fn.restype = args, result
    module = kernel.LoadLibraryExW(str(exe.resolve()), None, 0x22)
    if not module:
        raise ctypes.WinError(ctypes.get_last_error())
    seen = set()

    def add(kind, ordinal, language):
        if (kind, ordinal, language) in seen:
            return
        seen.add((kind, ordinal, language))
        resource = kernel.FindResourceW(module, ordinal, kind)
        if not resource:
            raise ValueError(f'{exe.name} is missing resource {kind}/{ordinal}')
        size = kernel.SizeofResource(module, resource)
        address = kernel.LockResource(kernel.LoadResource(module, resource))
        if not address or not size:
            raise ctypes.WinError(ctypes.get_last_error())
        block = ctypes.string_at(address, size)
        data.extend(struct.pack('<II4HIHHII', size, 32, 0xffff, kind, 0xffff, ordinal,
                                0, 0x1030, language, 0, 0))
        data.extend(block)
        data.extend(bytes(-size % 4))
        if kind in (12, 14):
            for i in range(struct.unpack_from('<H', block, 4)[0]):
                image_id = struct.unpack_from('<H', block, 6 + 14 * i + 12)[0]
                add(1 if kind == 12 else 3, image_id, language)

    try:
        with (ROOT / 'src/resources/artwork_groups.csv').open() as groups:
            for row in csv.DictReader(groups):
                add({'cursor': 12, 'icon': 14}[row['kind']], int(row['ordinal']), int(row['language']))
    finally:
        kernel.FreeLibrary(module)
    return data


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
    args = parser.parse_args()
    prepare(args.out, args.fetch)
    write_changed(args.out / 'artwork.res', artwork(args.game_dir / 'gamemd.exe'))
