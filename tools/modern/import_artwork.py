# SPDX-License-Identifier: MIT
"""Import the player's own Windows icons and cursors into a new dual-edition copy.

This file also ships by itself in the Win32 ZIP. Only Python's standard library
is needed. The original executables are opened exclusively as resource data.
"""
import argparse
import ctypes
from pathlib import Path
import shutil
import struct
import tempfile


CURSOR, ICON, DIALOG, GROUP_CURSOR, GROUP_ICON = 1, 3, 5, 12, 14
LANGUAGE = 1033
# Explorer uses the first group. Keep it separate from the window artwork
# imported from each game, including the images referenced by that group.
FILE_ICON = 91
GROUPS = ((GROUP_ICON, 93), (GROUP_ICON, 160), (GROUP_ICON, 161),
          (GROUP_ICON, 162), (GROUP_CURSOR, 104))
CHILD_TYPE = {GROUP_CURSOR: CURSOR, GROUP_ICON: ICON}
Art = dict[tuple[int, int], bytes]


def group_id(ordinal: int, yr: bool) -> int:
    # Keep the two window icons in sync with src/resources/edition_resources.h.
    if not yr:
        return ordinal
    return 92 if ordinal == 93 else 10000 + ordinal


def entries(kind: int, group: bytes):
    """Yield the offset, ID and declared byte size of each child image."""
    if len(group) < 6:
        raise ValueError('Truncated icon or cursor group')
    reserved, image_type, count = struct.unpack_from('<HHH', group)
    expected = 1 if kind == GROUP_ICON else 2
    if reserved or image_type != expected or not count or len(group) != 6 + 14 * count:
        raise ValueError('Invalid icon or cursor group')
    for offset in range(6, len(group), 14):
        size, ordinal = struct.unpack_from('<IH', group, offset + 8)
        if not ordinal or not size:
            raise ValueError('Invalid image reference')
        yield offset + 12, ordinal, size


class ResourceReader:
    """Map a Windows executable as resources, without loading code or DLLs."""
    def __init__(self, path: Path):
        self.path = path
        self.api = ctypes.WinDLL('kernel32', use_last_error=True)
        ptr, word = ctypes.c_void_p, ctypes.c_uint32
        for name, result, args in [
            ('LoadLibraryExW', ptr, [ctypes.c_wchar_p, ptr, word]),
            ('FreeLibrary', word, [ptr]), ('FindResourceW', ptr, [ptr, ptr, ptr]),
            ('LoadResource', ptr, [ptr, ptr]), ('LockResource', ptr, [ptr]),
            ('SizeofResource', word, [ptr, ptr])
        ]:
            fn = getattr(self.api, name)
            fn.argtypes, fn.restype = args, result

    def __enter__(self):
        # LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE
        self.module = self.api.LoadLibraryExW(str(self.path.resolve()), None, 0x60)
        if not self.module:
            raise ctypes.WinError(ctypes.get_last_error())
        return self

    def __exit__(self, *args):
        self.api.FreeLibrary(self.module)

    def read(self, kind: int, ordinal: int) -> bytes:
        resource = self.api.FindResourceW(self.module, ordinal, kind)
        if not resource:
            raise ValueError(f'{self.path.name} is missing resource {kind}/{ordinal}')
        size = self.api.SizeofResource(self.module, resource)
        address = self.api.LockResource(self.api.LoadResource(self.module, resource))
        if not address or not size:
            raise ctypes.WinError(ctypes.get_last_error())
        return ctypes.string_at(address, size)

    def artwork(self, yr_groups: bool = False, *, groups=GROUPS) -> Art:
        """Return logical group IDs plus the image IDs referenced by those groups."""
        result = {}
        for kind, ordinal in groups:
            group = self.read(kind, group_id(ordinal, yr_groups))
            result[kind, ordinal] = group
            for _, child, size in entries(kind, group):
                key = CHILD_TYPE[kind], child
                if key not in result:
                    result[key] = self.read(*key)
                if len(result[key]) != size:
                    raise ValueError(f'{self.path.name} has an inconsistent image size for {key}')
        return result


def merge(ra2: Art, yr: Art, file_icon: Art) -> Art:
    """Preserve the shell icon and relocate conflicting game images by type."""
    result = dict(file_icon)
    images = {}
    for expansion, resources in ((False, ra2), (True, yr)):
        # Group references are local to the source EXE. For example both
        # editions use RT_ICON 1, but those images have different pixels.
        for kind, ordinal in GROUPS:
            group = bytearray(resources[kind, ordinal])
            child_kind = CHILD_TYPE[kind]
            for offset, old, size in entries(kind, group):
                image = resources[child_kind, old]
                if len(image) != size:
                    raise ValueError(f'Invalid image size in group {ordinal}')
                image_key = child_kind, image
                if image_key not in images:
                    new = old
                    if (child_kind, new) in result:
                        new = next(i for i in range(10001, 65536) if (child_kind, i) not in result)
                    result[child_kind, new] = image
                    images[image_key] = new
                struct.pack_into('<H', group, offset, images[image_key])
            result[kind, group_id(ordinal, expansion)] = bytes(group)
    return result


def resource_file(art: Art) -> bytes:
    """Serialize the linker's Win32 .res stream in stable type and ID order."""
    data = bytearray(struct.pack('<IIHHHH16x', 0, 32, 0xffff, 0, 0xffff, 0))
    for (kind, ordinal), block in sorted(art.items()):
        data.extend(struct.pack('<II4HIHHII', len(block), 32, 0xffff, kind, 0xffff, ordinal,
                                0, 0x1030, LANGUAGE, 0, 0))
        data.extend(block)
        data.extend(bytes(-len(block) % 4))
    return bytes(data)


def read_player(path: Path) -> tuple[Art, Art, Art, Art]:
    """Read the two games and the file icon, then inventory their physical IDs."""
    with ResourceReader(path) as reader:
        # Retail EXEs do not contain both main menu templates.
        reader.read(DIALOG, 226)
        reader.read(DIALOG, 10226)
        ra2, yr = reader.artwork(), reader.artwork(yr_groups=True)
        file_icon = reader.artwork(groups=((GROUP_ICON, FILE_ICON),))
    physical = file_icon | ra2
    for (kind, ordinal), data in yr.items():
        physical[kind, group_id(ordinal, True) if kind in CHILD_TYPE else ordinal] = data
    return ra2, yr, file_icon, physical


def update_copy(path: Path, before: Art, after: Art):
    """Update only known artwork resources on the unpublished temporary copy."""
    api = ctypes.WinDLL('kernel32', use_last_error=True)
    ptr, word = ctypes.c_void_p, ctypes.c_uint32
    api.BeginUpdateResourceW.argtypes = [ctypes.c_wchar_p, word]
    api.BeginUpdateResourceW.restype = ptr
    api.UpdateResourceW.argtypes = [ptr, ptr, ptr, ctypes.c_uint16, ctypes.c_char_p, word]
    api.UpdateResourceW.restype = word
    api.EndUpdateResourceW.argtypes = [ptr, word]
    api.EndUpdateResourceW.restype = word
    handle = api.BeginUpdateResourceW(str(path), False)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        for key in sorted(before.keys() | after.keys()):
            block = after.get(key)
            if block == before.get(key):
                continue
            # Passing NULL removes an obsolete image no longer referenced
            # by either group. The dialog and version resources never enter here.
            if not api.UpdateResourceW(handle, *key, LANGUAGE, block, len(block) if block else 0):
                raise ctypes.WinError(ctypes.get_last_error())
    except BaseException:
        api.EndUpdateResourceW(handle, True)
        raise
    if not api.EndUpdateResourceW(handle, False):
        raise ctypes.WinError(ctypes.get_last_error())


def import_artwork(game_dir: Path, exe: Path, out: Path):
    """Build an independent local copy, leaving missing editions unchanged."""
    if out.exists():
        raise FileExistsError(f'Refusing to overwrite {out}')
    if not out.parent.is_dir():
        raise FileNotFoundError(f'Output directory does not exist: {out.parent}')
    if not exe.is_file():
        raise FileNotFoundError(f'Modern player not found: {exe}')
    sources = [game_dir / name for name in ('game.exe', 'gamemd.exe')]
    if not any(source.is_file() for source in sources):
        raise FileNotFoundError(f'No game.exe or gamemd.exe in {game_dir}')
    ra2, yr, file_icon, before = read_player(exe)
    editions = [ra2, yr]
    imported = []
    for index, source in enumerate(sources):
        if source.is_file():
            with ResourceReader(source) as reader:
                editions[index] = reader.artwork()
            imported.append(source.name)
    after = merge(*editions, file_icon)
    with tempfile.TemporaryDirectory(dir=out.parent, prefix='ra2-art-') as work:
        copy = Path(work) / 'player.exe'
        shutil.copyfile(exe, copy)
        if before != after:
            update_copy(copy, before, after)
        if read_player(copy)[-1] != after:
            raise ValueError('Artwork verification failed')
        # On Windows rename fails if the destination appeared during import.
        copy.rename(out)
    return imported


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', required=True, type=Path,
                        help='original installation with game.exe and/or gamemd.exe')
    parser.add_argument('--exe', type=Path, default=Path(__file__).with_name('gamemd-modern.exe'),
                        help='dual-edition player (default: gamemd-modern.exe next to this script)')
    parser.add_argument('--out', type=Path,
                        help='new EXE (default: gamemd-modern-local.exe next to the player)')
    args = parser.parse_args()
    out = args.out or args.exe.with_name('gamemd-modern-local.exe')
    try:
        imported = import_artwork(args.game_dir, args.exe, out)
    except (ValueError, OSError) as error:
        parser.exit(1, f'Artwork import failed: {error}\n')
    print(f'Imported {", ".join(imported)} artwork into {out}')


if __name__ == '__main__':
    main()
