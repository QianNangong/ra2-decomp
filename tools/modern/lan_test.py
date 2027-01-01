"""Build and run a two-process LAN test with a v145 x86 developer prompt."""

import argparse
import os
from pathlib import Path
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import zlib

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


def pair(exe: Path, configuration: str, host_edition: str, guest_edition: str):
    env = dict(os.environ)
    env["PATH"] = str(ROOT / "build/modern" / configuration) + os.pathsep + env["PATH"]
    with tempfile.TemporaryDirectory(prefix="pair-", dir=OUT) as tmp:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind(("127.0.0.1", 0))
            port = str(sock.getsockname()[1])

        def launch(role: str):
            cwd = Path(tmp) / role
            cwd.mkdir()
            edition = host_edition if role == "host" else guest_edition
            switches = ["-" + edition]
            if guest_edition != host_edition:
                switches.append("isolated")
            return subprocess.Popen([exe, role, port, *switches], cwd=cwd, env=env)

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
    print(f"{configuration}: {host_edition} host and {guest_edition} guest passed on loopback")


def check_maps(exe: Path, configuration: str):
    env = dict(os.environ)
    env["PATH"] = str(ROOT / "build/modern" / configuration) + os.pathsep + env["PATH"]
    with tempfile.TemporaryDirectory(prefix="maps-", dir=OUT) as tmp:
        directory = Path(tmp)

        def packet(name, title):
            return (f"[MultiMaps]\n1={name}\n[{name}]\nDescriptionText={title}\n"
                    "MinPlayers=2\nMaxPlayers=6\n").encode("ascii")

        for edition, tag, ext, archive, index in (
                ("RA2", "", "MPR", "MMX", 11), ("YR", "MD", "YRM", "YRO", 22)):
            (directory / f"MISSIONS{tag}.PKT").write_bytes(packet(f"Retail{tag}", edition))
            (directory / f"MPModes{tag}.ini").write_text(
                f"[Battle]\n{index}=Name,Tip,Battle{tag}.ini,{edition},{edition == 'RA2'}\n"
                f"[Cooperative]\n33=Coop,Tip,Coop{tag}.ini,coop,false\n"
                f"[ManBattle]\n42=Man,Tip,Man{tag}.ini,man,true\n"
                f"[Siege]\n47=Siege,Tip,Siege{tag}.ini,siege,true\n"
                f"[Unholy]\n64=Unholy,Tip,Unholy{tag}.ini,unholy,true\n"
                f"[FreeForAll]\n82=Free,Tip,Free{tag}.ini,free,true\n",
                encoding="ascii")
            roster = ("CampaignPlayer=Americans, British\nCampaignEnemy=Russians\nCampaignAI=Hard\n"
                      if edition == "RA2" else
                      "CampaignPlayer1=Americans\nCampaignPlayer2=French\nCampaignEnemy1=Russians\n"
                      "CampaignEnemy2=YuriCountry\nCampaignAI=Easy\nCampaignLoadScreen=Coop1\n")
            (directory / f"CoopCamp{tag}.ini").write_text(
                "[Campaigns]\n1=Test\n[Test]\nCampaignName=Title\nNumberOfCampaignMaps=2\n"
                "Map1=TestA,TestB,TestC\nMap2=NextA,NextB,NextC\n" + roster, encoding="ascii")
            (directory / f"Custom.{ext}").write_text(
                f"[Basic]\nGameMode={edition}\nName={edition}\n[Waypoints]\n0=10\n1=20\n2=30\n3=40\n"
                f"[MapPack]\n1={'Q' * 8192}\n"
                f"[Digest]\n1={edition}-DIGEST", encoding="ascii")
            (directory / f"Plain.{ext}").write_text("[Basic]\nName=Plain", encoding="ascii")
            (directory / f"Empty.{ext}").write_text("[Map]\nSize=1", encoding="ascii")
            for theater in ("TEMPERATE", "Snow", "urban", "Desert", "NEWURBAN", "lunar", "unknown"):
                (directory / f"{theater}.{ext}").write_text(
                    f"[Basic]\nName={theater}\n[Map]\nTheater={theater}\n", encoding="ascii")
            # A one-member Westwood map archive. The key is eight bytes,
            # so the engine needs no padding before it computes the CRC.
            data = packet(f"Pack{tag}", edition)
            header = struct.pack("<HIIII", 1, len(data), zlib.crc32(b"DUAL.PKT"), 0, len(data))
            (directory / f"DUAL.{archive}").write_bytes(header + data)
        (directory / "Second.PKT").write_bytes(packet("Second", "Second").replace(b"1=Second", b"2=Second"))
        for name, theater in (("First", "Urban"), ("Sand", "Desert"), ("UnknownMap", "Unknown")):
            (directory / f"{name}.PKT").write_bytes(packet(name, name))
            (directory / f"{name}.MAP").write_text(
                f"[Basic]\nName={name}\n[Map]\nTheater={theater}\n[Digest]\n1=Test\n", encoding="ascii")
        (directory / "DUAL.PKT").write_bytes(packet("WrongLoose", "Wrong"))
        for edition in ("RA2", "YR"):
            subprocess.run([exe, "maps", "-" + edition], cwd=directory, env=env, check=True, timeout=15)


def run(exe: Path, configuration: str):
    check_maps(exe, configuration)
    for host in ("YR", "RA2"):
        for guest in ("YR", "RA2"):
            pair(exe, configuration, host, guest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--configuration", choices=("Release", "Smoke"), default="Release")
    args = parser.parse_args()
    run(build(args.configuration), args.configuration)
