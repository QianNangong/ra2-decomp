"""Build and run a two-process LAN test with a v145 x86 developer prompt."""

import argparse
import os
from pathlib import Path
import shutil
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/lan_tests"


def build(configuration: str) -> Path:
    objects = sorted((ROOT / "build/modern" / configuration / "obj").rglob("*.obj"))
    if not objects:
        raise SystemExit(f"Build the {configuration} Win32 game first")
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / "lan_peer.exe"
    subprocess.run(["cl", "/nologo", "/c", "/std:c++17", "/O1", "/Gy", "/Gr", "/MT", "/EHsc",
                    "/utf-8", "/Zc:wchar_t-", "/DNDEBUG", "/DWIN32", "/DWINVER=0x0601",
                    "/D_WIN32_WINNT=0x0601", "/D_USE_32BIT_TIME_T", "/D_CRT_SECURE_NO_WARNINGS",
                    "/D_CRT_NONSTDC_NO_WARNINGS", "/Iinclude", "/Ibuild/modern/include",
                    "/Fo" + str(OUT) + "\\", "tests/lan_peer.cpp"], cwd=ROOT, check=True)
    response = OUT / "lan_peer.rsp"
    response.write_text("\n".join(f'"{p.relative_to(ROOT)}"' for p in objects), encoding="utf-8")
    libs = ("kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32 uuid winmm wsock32 "
            "dsound dxguid version comctl32 imm32 comsupp d2d1 msimg32").split()
    linker = Path(shutil.which("cl")).with_name("link.exe")
    subprocess.run([linker, "/nologo", "/OPT:REF", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE,6.01",
                    "/out:" + str(exe), OUT / "lan_peer.obj", "@" + str(response),
                    "build/modern/binkw32.lib", *(name + ".lib" for name in libs)], cwd=ROOT, check=True)
    return exe


def run(exe: Path, configuration: str):
    env = dict(os.environ)
    env["PATH"] = str(ROOT / "build/modern" / configuration) + os.pathsep + env["PATH"]
    with tempfile.TemporaryDirectory(prefix="pair-", dir=OUT) as tmp:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("127.0.0.1", 0))
            port = str(sock.getsockname()[1])

        def launch(role: str):
            cwd = Path(tmp) / role
            cwd.mkdir()
            return subprocess.Popen([exe, role, port], cwd=cwd, env=env)

        with launch("host") as host:
            try:
                ready = Path(tmp) / "host/ready"
                deadline = time.monotonic() + 8
                while not ready.exists():
                    if host.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(f"LAN host failed to start (exit {host.poll()})")
                    time.sleep(0.01)
                with launch("guest") as guest:
                    try:
                        if guest.wait(20) != 0:
                            raise RuntimeError(f"LAN guest failed (exit {guest.returncode})")
                        if host.wait(8) != 0:
                            raise RuntimeError(f"LAN host failed (exit {host.returncode})")
                    finally:
                        if guest.poll() is None:
                            guest.kill()
            finally:
                if host.poll() is None:
                    host.kill()
    print(f"{configuration}: two game processes passed on 127.0.0.1 and 127.0.0.2")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--configuration", choices=("Release", "Smoke"), default="Release")
    args = parser.parse_args()
    run(build(args.configuration), args.configuration)
