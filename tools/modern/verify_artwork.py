# SPDX-License-Identifier: MIT
"""Verify the dual-edition dialog templates and Windows imagery without running the game."""
import argparse
import ctypes
import hashlib
from pathlib import Path
import struct

import build_version
import fallback_artwork
import import_artwork as art
import prepare


# Sorted (logical ID, byte length, template bytes) from the original English
# dialog resources. These cover the classes, font, control order and CSF keys.
DIALOG_HASHES = (
    '7fa19245ae8a8b02c4e42d710e5690be34c885a0565f3121c74f292cd5b36d96',
    'f905c14f3f237cee1d558b31cfed3ee3ae8ef92929a2f12b77cc575e48e9c928',
)


def ordinals(reader, kind):
    ptr = ctypes.c_void_p
    callback = ctypes.WINFUNCTYPE(ctypes.c_int, ptr, ptr, ptr, ptr)
    found = set()

    @callback
    def visit(module, resource_type, name, context):
        found.add(name)
        return True

    enum = reader.api.EnumResourceNamesW
    enum.argtypes = [ptr, ptr, callback, ptr]
    enum.restype = ctypes.c_int
    if not enum(reader.module, kind, visit, None):
        raise ctypes.WinError(ctypes.get_last_error())
    return found


def check_dialogs(reader):
    ids = ordinals(reader, art.DIALOG)
    normal = {i for i in ids if i < 10000}
    variants = {i - 10000 for i in ids if i >= 10000}
    if len(ids) != 157 or len(variants) != 58 or not variants <= normal:
        raise ValueError('Unexpected dialog IDs or duplicate template count')
    for yr, skip in enumerate(({304, 305}, {300})):
        digest = hashlib.sha256()
        for logical in sorted(normal - skip):
            data = reader.read(art.DIALOG, logical + 10000 if yr and logical in variants else logical)
            digest.update(struct.pack('<HI', logical, len(data)))
            digest.update(data)
        if digest.hexdigest() != DIALOG_HASHES[yr]:
            raise ValueError(f'{"YR" if yr else "RA2"} dialog templates differ from the original')
    menu = '1d2cd4c0f93085023d31e99fd39596ae416e1a7656318bf5e71341b400501afd'
    if ordinals(reader, 4) != {160} or hashlib.sha256(reader.read(4, 160)).hexdigest() != menu:
        raise ValueError('Expected the original shared mode menu')


def check_version(reader, parts):
    """Check both the fixed numbers and the localized strings shown by Explorer."""
    if ordinals(reader, 16) != {1}:
        raise ValueError('Expected a single RT_VERSION resource with ID 1')
    resource = ctypes.create_string_buffer(reader.read(16, 1))
    query = ctypes.WinDLL('version').VerQueryValueW
    query.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_void_p),
                      ctypes.POINTER(ctypes.c_uint)]
    query.restype = ctypes.c_int

    def field(key, text=False):
        pointer, length = ctypes.c_void_p(), ctypes.c_uint()
        if not query(resource, key, ctypes.byref(pointer), ctypes.byref(length)) or not pointer.value:
            raise ValueError(f'Missing version field {key}')
        if text:
            return ctypes.wstring_at(pointer, length.value).rstrip('\0')
        return ctypes.string_at(pointer, length.value)

    fixed = field('\\')
    if len(fixed) != 52 or struct.unpack_from('<I', fixed)[0] != 0xfeef04bd:
        raise ValueError('Invalid VS_FIXEDFILEINFO')
    high, low = parts[0] << 16 | parts[1], parts[2] << 16 | parts[3]
    version = '.'.join(map(str, parts))
    if struct.unpack_from('<4I', fixed, 8) != (high, low, high, low):
        raise ValueError(f'Expected numeric file and product version {version}')
    if field(r'\VarFileInfo\Translation') != struct.pack('<HH', 0x409, 1200):
        raise ValueError('Expected the English Unicode version table')
    for key, expected in {
        'FileDescription': "Main executable for Red Alert 2 & Yuri's Revenge",
        'ProductName': "Command & Conquer : Red Alert 2 & Yuri's Revenge",
        'FileVersion': version,
        'ProductVersion': version,
    }.items():
        actual = field('\\StringFileInfo\\040904b0\\' + key, text=True)
        if actual != expected:
            raise ValueError(f'{key} is {actual!r}, expected {expected!r}')


def check_art(reader, game_dir):
    expected = []
    for expansion, name in enumerate(('game.exe', 'gamemd.exe')):
        if game_dir and (game_dir / name).is_file():
            with art.ResourceReader(game_dir / name) as source:
                expected.append(source.artwork())
        else:
            expected.append(fallback_artwork.artwork(expansion))
    images = art.merge(*expected, prepare.file_icon())
    for kind in (art.ICON, art.CURSOR, art.GROUP_ICON, art.GROUP_CURSOR):
        if ordinals(reader, kind) != {i for t, i in images if t == kind}:
            raise ValueError(f'Unexpected or missing resource of type {kind}')
    for key, block in images.items():
        if reader.read(*key) != block:
            raise ValueError(f'Artwork differs for resource {key}')
    if min(ordinals(reader, art.GROUP_ICON)) != art.FILE_ICON:
        raise ValueError('The first icon group must be the three-faction file icon')
    api = ctypes.WinDLL('user32', use_last_error=True)
    ptr, word = ctypes.c_void_p, ctypes.c_int
    api.LoadImageW.argtypes = [ptr, ptr, word, word, word, word]
    api.LoadImageW.restype = ptr
    api.DestroyCursor.argtypes = api.DestroyIcon.argtypes = [ptr]
    for kind in (art.GROUP_ICON, art.GROUP_CURSOR):
        for ordinal in ordinals(reader, kind):
            cursor = kind == art.GROUP_CURSOR
            if ordinal == art.FILE_ICON:
                sizes = prepare.ICON_SIZES
            elif ordinal in (92, 93):
                sizes = (16, 24, 32, 48, 64, 128, 256)
            else:
                sizes = (32 if cursor else 16,)
            for size in sizes:
                handle = api.LoadImageW(reader.module, ordinal, 2 if cursor else 1, size, size, 0)
                if not handle:
                    raise ctypes.WinError(ctypes.get_last_error())
                (api.DestroyCursor if cursor else api.DestroyIcon)(handle)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('exe', type=Path)
    parser.add_argument('--game-dir', type=Path, help='check installed artwork instead of public artwork')
    parser.add_argument('--commit-count', help='expected Git history count for a source archive')
    args = parser.parse_args()
    parts = build_version.version_parts(build_version.commit_count(args.commit_count))
    with art.ResourceReader(args.exe) as player:
        check_dialogs(player)
        check_version(player, parts)
        check_art(player, args.game_dir)
    print('Verified RA2 (97 dialogs) and YR (98 dialogs), shared menu, icons, cursors and version ' +
          '.'.join(map(str, parts)))
