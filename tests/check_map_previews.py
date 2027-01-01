# SPDX-License-Identifier: GPL-3.0-or-later
"""Pass stock PreviewPack and CSF data to the display test in memory."""

from pathlib import Path
import base64
import re
import struct
import subprocess
import sys


def stock_strings(data: bytes) -> bytes:
    start = data.find(b" FSC\x03\x00\x00\x00")
    if start < 0:
        raise ValueError("No stock CSF header")
    labels, values = struct.unpack_from("<II", data, start + 8)
    position = start + 24
    for _ in range(labels):
        signature, count, length = struct.unpack_from("<4sII", data, position)
        if signature != b" LBL":
            raise ValueError("Unexpected label header")
        position += 12 + length
        values -= count
        for _ in range(count):
            signature, length = struct.unpack_from("<4sI", data, position)
            if signature not in (b" RTS", b"WRTS"):
                raise ValueError("Unexpected value header")
            position += 8 + length * 2
            if signature == b"WRTS":
                position += 4 + struct.unpack_from("<I", data, position)[0]
    if values or position > len(data):
        raise ValueError("Incomplete string table")
    return data[start:position]


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    game = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "Command & Conquer Red Alert II"
    pattern = re.compile(
        rb"\[Preview\]\s+Size\s*=\s*\d+,\d+,(\d+),(\d+)\s+"
        rb"\[PreviewPack\]\s+((?:\d+=[A-Za-z0-9+/=]+\s*)+)",
        re.IGNORECASE,
    )
    stream = bytearray()
    expansion = (game / "ra2md.mix").is_file()
    for name in (("MULTI.MIX", "multimd.mix") if expansion else ("MULTI.MIX",)):
        data = (game / name).read_bytes()
        count = 0
        for match in pattern.finditer(data):
            encoded = b"".join(row.split(b"=", 1)[1] for row in match[3].splitlines() if b"=" in row)
            packed = base64.b64decode(encoded, validate=True)
            stream.extend(struct.pack("<iii", int(match[1]), int(match[2]), len(packed)))
            stream.extend(packed)
            count += 1
        if not count or count != data.lower().count(b"[previewpack]"):
            raise ValueError(f"Could not enumerate every PreviewPack in {name}")
    executable = root / "build/display/display_test.exe"
    subprocess.run([executable, "--preview-stream"], input=stream, check=True)

    stream.clear()
    for name in (("language.mix", "langmd.mix") if expansion else ("language.mix",)):
        table = stock_strings((game / name).read_bytes())
        stream.extend(struct.pack("<I", len(table)))
        stream.extend(table)
    subprocess.run([executable, "--csf-stream"], input=stream, check=True)


if __name__ == "__main__":
    main()
