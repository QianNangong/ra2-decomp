# SPDX-License-Identifier: GPL-3.0-or-later
"""Run after prepare.py in a Win32 v145 Developer Command Prompt."""

import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build" / "save_tests"
HEADER_SIZE = 440
EDITION_OFFSET = 432
EDITIONS = {"RA2": 1, "YR": 2}


def build(engine=False, configuration="Release") -> Path:
    out = OUT
    out.mkdir(parents=True, exist_ok=True)
    flags = ["cl", "/nologo", "/std:c++17", "/O1", "/Gy", "/Gr", "/MT", "/EHsc", "/utf-8",
             "/Zc:wchar_t-", "/DNDEBUG", "/DWIN32", "/DWINVER=0x0601", "/D_WIN32_WINNT=0x0601",
             "/D_USE_32BIT_TIME_T", "/D_CRT_SECURE_NO_WARNINGS", "/D_CRT_NONSTDC_NO_WARNINGS",
             "/Iinclude", "/Ibuild/modern/include", "/Fo" + str(out) + "\\"]
    if engine:
        exe = out / "save_fields.exe"
        objs = sorted((ROOT / "build/modern" / configuration / "obj").rglob("*.obj"))
        if not objs:
            raise SystemExit(f"Build the {configuration} Win32 game first")
        subprocess.run([*flags, "/c", "tests/save_fields.cpp"], cwd=ROOT, check=True)
        rsp = out / "save_fields.rsp"
        rsp.write_text("\n".join(f'"{f.relative_to(ROOT)}"' for f in objs), encoding="utf-8")
        libs = ("kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32 uuid winmm wsock32 "
                "dsound dxguid version comctl32 imm32 comsupp d2d1 msimg32").split()
        linker = Path(shutil.which("cl")).with_name("link.exe")
        subprocess.run([linker, "/nologo", "/OPT:REF", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE,6.01",
                        "/out:" + str(exe), out / "save_fields.obj", "@" + str(rsp),
                        "build/modern/binkw32.lib", *(name + ".lib" for name in libs)], cwd=ROOT, check=True)
        return exe

    exe = out / "save_archive.exe"
    sources = ["tests/save_archive.cpp", "src/savearchive.cpp", "src/savever.cpp",
               "src/swizzle.cpp", "src/ra2_i.cpp"]
    subprocess.run([*flags, "/Fe" + str(exe),
                    *sources, "/link", "/OPT:REF", "ole32.lib", "uuid.lib"], cwd=ROOT, check=True)
    return exe


def tests(exe: Path, root: Path, edition: str) -> None:
    directory = root / "Saves" / edition

    def run(mode, filename):
        subprocess.run([exe, mode, filename, "-" + edition], cwd=root, check=True)

    for name in ("SAVE0001.SAV", "AUTOSAVE.sav", "SAVEGAME.NET"):
        # Even a valid current-format save in the game directory is invisible.
        sentinel = b"pre-existing root data"
        (root / name).write_bytes(sentinel)
        run("write", name)
        original = (directory / name).read_bytes()
        if (root / name).read_bytes() != sentinel:
            raise AssertionError("overwrote a root-level save")
        if struct.unpack_from("<I", original, EDITION_OFFSET)[0] != EDITIONS[edition]:
            raise AssertionError("wrong edition in header")
        (root / "root-only.sav").write_bytes(original)
        run("reject-header", "root-only.sav")
        other = "RA2" if edition == "YR" else "YR"
        copied = root / "Saves" / other / "copied.sav"
        copied.parent.mkdir(parents=True, exist_ok=True)
        copied.write_bytes(original)
        subprocess.run([exe, "reject-header", copied.name, "-" + other], cwd=root, check=True)
        run("read", name)
        if any(directory.glob("*.tmp")) or original != (directory / name).read_bytes():
            raise AssertionError("failed save left a temporary file or clobbered the last save")
        run("write", name)
        if original != (directory / name).read_bytes():
            raise AssertionError("equivalent saves from independent processes differ")

    def reject(data, mode="reject"):
        (directory / "damaged.SAV").write_bytes(data)
        run(mode, "damaged.SAV")

    def replace32(offset, value):
        # Recompute CRCs to check graph validation independently of transport corruption.
        edited = bytearray(original)
        struct.pack_into("<I", edited, offset, value)
        struct.pack_into("<I", edited, 24, zlib.crc32(edited[HEADER_SIZE:]))
        struct.pack_into("<I", edited, HEADER_SIZE - 4, zlib.crc32(edited[:HEADER_SIZE - 4]))
        return edited

    if original[:8] != b"RA2SAVE\0":
        raise AssertionError("unexpected save signature")
    length, links, objects = struct.unpack_from("<III", original, 12)
    if (links, objects) != (4, 2):
        raise AssertionError("unexpected reference table")
    if struct.unpack_from("<7I", original, HEADER_SIZE) != (2, 1, 1001, 2, 2, 1002, 1):
        raise AssertionError("expected persistent IDs 1 and 2")
    reject(b"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1" + bytes(1024))
    reject(replace32(EDITION_OFFSET, 0), "reject-header")
    for previous in (0x0200000c, 0x0200000d, 0x0200000e):
        reject(replace32(8, previous), "reject-header")
    for name in (r"..\other.sav", r"..\..\SAVE0001.SAV", "nested/save.sav",
                 "file.sav:alternate", str(root / "root-only.sav")):
        run("reject-path", name)
    reject(original[:HEADER_SIZE - 1])
    reject(original[:-1])
    reject(original + b"\xff")
    reject(replace32(8, 1))
    for offset in (49, HEADER_SIZE + 2, len(original) - 1):
        edited = bytearray(original)
        edited[offset] ^= 0x20
        reject(edited)
    reject(replace32(HEADER_SIZE + 12, 3))  # out of range reference
    reject(replace32(HEADER_SIZE + 16, 1))  # duplicate definition
    reject(replace32(HEADER_SIZE + length, 4))  # missing definition
    reject(replace32(HEADER_SIZE + length + 4, 4))  # overlapping ID slots
    reject(replace32(HEADER_SIZE + length, 0xffffffff))  # invalid offset
    reject(replace32(HEADER_SIZE, 0xffffffff), "reject-count")
    reject(replace32(HEADER_SIZE, 0x7fffffff), "reject-count")
    print(f"{edition}: save directory and edition isolation, references, corruption and replacement passed")


def engine_tests(exe: Path, configuration: str, root: Path):
    env = dict(os.environ)
    env["PATH"] = str(ROOT / "build/modern" / configuration) + os.pathsep + env["PATH"]
    sentinel = b"original, untouched"
    legacy = ("SAVE0001.SAV", "AUTOSAVE.sav", "SAVEGAME.NET", "coopsave.ini", "RandMap.Sed", "SAVE0001.SED")
    for name in legacy:
        (root / name).write_bytes(sentinel)
    caches = [root / "rmcache", *(root / "Saves" / e / "rmcache" for e in EDITIONS)]
    counts = [71] * len(caches)
    for cache in caches:
        cache.mkdir(parents=True)
        for i in range(71):
            (cache / f"{i:08x}.mmp").touch()
    for mode in ("write", "read"):
        for index, edition in enumerate(EDITIONS, 1):
            subprocess.run([exe, mode, "-" + edition], cwd=root, env=env, check=True, timeout=30)
            if mode == "read":
                counts[index] = 70
            if counts != [len(list(cache.glob("*.mmp"))) for cache in caches]:
                raise AssertionError(f"{edition}: cleaned the wrong preview cache")
            if any((root / name).read_bytes() != sentinel for name in legacy):
                raise AssertionError(f"{edition}: modified a legacy file")
            if any(root.rglob("*.tmp")):
                raise AssertionError(f"{edition}: failed to clean up a temporary file")
    print("Game object saves, co-op campaigns, map seeds and preview cache isolation passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, help="use an existing save_archive test executable")
    parser.add_argument("--engine", action="store_true", help="also link and test the built Win32 game classes")
    parser.add_argument("--configuration", choices=("Release", "Smoke"), default="Release",
                        help="previously built game configuration for --engine")
    args = parser.parse_args()
    binary = args.exe.resolve() if args.exe else build()
    with tempfile.TemporaryDirectory(prefix="roundtrip-", dir=binary.parent) as tmp:
        for edition in EDITIONS:
            tests(binary, Path(tmp), edition)
    if args.engine:
        fields = build(engine=True, configuration=args.configuration)
        with tempfile.TemporaryDirectory(prefix="fields-", dir=fields.parent) as tmp:
            engine_tests(fields, args.configuration, Path(tmp))
