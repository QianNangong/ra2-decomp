# SPDX-License-Identifier: MIT
"""Run the dedicated Win32 LAN target on two inactive, private test desktops."""
import argparse
import ctypes
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import time

import win32event
import win32process

from stage import ROOT, stage

LAN = ROOT / "build/modern/Lan"
EXE = LAN / "bin/gamemd-modern.exe"
ROLES = ("host", "guest")


def stage_data(game_dir):
    source = game_dir.resolve()
    if source == LAN or LAN in source.parents or source in LAN.parents:
        raise SystemExit("Use an installation separate from the LAN test directories")
    for role in ROLES:
        directory = LAN / role
        if directory.resolve() != directory:
            raise SystemExit("A dedicated local LAN test directory is required")
        stage(source, f"Lan/{role}")


def prepare(resume=False):
    if not EXE.exists() or b"TEST LAN private desktop" not in EXE.read_bytes():
        raise SystemExit("Build Release Win32 with /p:RA2GameTests=true /p:RA2LanTests=true first")
    for role in ROLES:
        directory = LAN / role
        if directory.resolve() != directory or not (directory / "ra2.mix").exists():
            raise SystemExit(f"Stage an independent copy of the game with --stage-only first ({role})")
        if resume:
            if not (directory / "SAVEGAME.NET").is_file() or not (directory / "saved.txt").is_file():
                raise SystemExit(f"Missing synchronized network save for {role}")
        else:
            for filename in ("saved.txt", "SAVEGAME.NET"):
                (directory / filename).unlink(missing_ok=True)
        for filename in ("smoke.log", "initial.txt", "final.txt", "final.png", "synchronized", "exit"):
            (directory / filename).unlink(missing_ok=True)
        target = directory / "gamemd-lan-test.exe"
        if target.is_symlink():
            raise SystemExit("Expected a local test executable")
        shutil.copyfile(EXE, target)


def run(timeout, resume=False):
    # Bind only a loopback endpoint to pick an available UDP port.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    user = ctypes.WinDLL("user32", use_last_error=True)
    user.CreateDesktopW.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_void_p,
                                    ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p]
    user.CreateDesktopW.restype = ctypes.c_void_p
    user.CloseDesktop.argtypes = [ctypes.c_void_p]
    desktops = []
    processes = {}
    exit_codes = {}
    try:
        for role in ROLES:
            directory = LAN / role
            exe = directory / "gamemd-lan-test.exe"
            startup = win32process.STARTUPINFO()
            startup.lpDesktop = f"RA2GameTest-LAN-{os.getpid()}-{role}"
            startup.dwFlags = subprocess.STARTF_USESHOWWINDOW
            # Normal painting, but only on this private desktop. Neither
            # desktop is ever activated or given real keyboard/mouse input.
            startup.wShowWindow = 1
            desktop = user.CreateDesktopW(startup.lpDesktop, None, None, 0, 0x01ff, None)
            if not desktop:
                raise ctypes.WinError(ctypes.get_last_error())
            desktops.append(desktop)
            switches = ["-XQ", "-WIN", "-800x600", "-test-skirmish",
                        f"-test-lan-{role}", f"-test-port={port}"]
            if resume:
                switches.append("-test-lan-resume")
            child, thread, _, _ = win32process.CreateProcess(
                str(exe), subprocess.list2cmdline([str(exe), *switches]), None, None,
                False, 0, None, str(directory), startup)
            processes[role] = child
            thread.Close()
        end = time.monotonic() + timeout
        barrier = False
        while time.monotonic() < end:
            if not barrier and all((LAN / role / "synchronized").exists() for role in ROLES):
                for role in ROLES:
                    (LAN / role / "exit").touch()
                barrier = True
            for role, child in processes.items():
                if win32event.WaitForSingleObject(child, 0) != win32event.WAIT_TIMEOUT:
                    exit_codes[role] = win32process.GetExitCodeProcess(child)
            if len(exit_codes) == 2 or (exit_codes and not barrier):
                break
            time.sleep(0.08)
    finally:
        for role, child in processes.items():
            if win32event.WaitForSingleObject(child, 0) == win32event.WAIT_TIMEOUT:
                win32process.TerminateProcess(child, 124)
                win32event.WaitForSingleObject(child, 5000)
            exit_codes[role] = win32process.GetExitCodeProcess(child)
            child.Close()
        for desktop in desktops:
            user.CloseDesktop(desktop)
    return exit_codes


def check(codes, resume=False):
    traces = []
    deployments = {}
    ok = True
    for role in ROLES:
        path = LAN / role / "smoke.log"
        log = path.read_text(errors="replace") if path.exists() else ""
        print(f"{role}: exit 0x{codes[role]:08x}")
        print("\n".join(line for line in log.splitlines() if line.startswith("TEST LAN")))
        action = "TEST LAN loaded at frame" if resume else "TEST LAN saved at frame"
        if codes[role] or "Fault " in log or action not in log or any(marker not in log for marker in (
                "TEST LAN joined", "TEST scenario started", "TEST LAN queued deployment",
                "TEST LAN shroud exclusions checked", "TEST LAN synchronized", "TEST LAN shutdown complete")):
            print(log[-900:])
            ok = False
        traces.append(re.findall(r"^TEST LAN frame .*", log, re.M))
        deployments[role] = re.findall(r"^TEST LAN queued deployment (\d+) at frame (\d+)$", log, re.M)
    if not ok:
        raise SystemExit("Both games must start, synchronize and close cleanly")
    if traces[0] != traces[1] or len(traces[0]) != (9 if resume else 11):
        raise SystemExit("The simulation CRC or frame progression differs")
    snapshots = {}
    for name in ("initial.txt", "final.txt"):
        state = [(LAN / role / name).read_bytes().splitlines() for role in ROLES]
        # The local player differs. The map, frame, RNG and game objects must match.
        if not all(state) or state[0][0].split(b" player ")[0] != state[1][0].split(b" player ")[0]:
            raise SystemExit(f"{name}: wrong map or frame")
        if state[0][0] == state[1][0] or state[0][1:] != state[1][1:]:
            raise SystemExit(f"{name}: expected two different player identities and matching simulation state")
        snapshots[name] = state
        print(f"{name}: {len(state[0]) - 1} matching state records")
    for index, role in enumerate(ROLES):
        before = snapshots["initial.txt"][index]
        after = snapshots["final.txt"][index]
        local = before[0].rsplit(b" player ", 1)[-1]
        if after[0].rsplit(b" player ", 1)[-1] != local:
            raise SystemExit(f"{role}: local player changed during the game")
        if len(deployments[role]) != 1 or int(deployments[role][0][1]) != (25 if index == 0 else 45):
            raise SystemExit(f"{role}: expected one local deployment")
        unit = b"vehicle " + deployments[role][0][0].encode() + b" house " + local + b" "
        if not any(row.startswith(unit) for row in before) or any(row.startswith(unit) for row in after):
            raise SystemExit(f"{role}: the original construction vehicle was not deployed")
        def buildings(rows):
            return sum(row.startswith(b"building ") and b" house " + local + b" " in row for row in rows)
        if buildings(after) != buildings(before) + 1:
            raise SystemExit(f"{role}: expected one new construction yard")
    print("Two native LAN clients reached frame 150 on the same map and exited cleanly.")
    return traces[0]


def roundtrip():
    prepare()
    baseline = check(run(90))
    for role in ROLES:
        directory = LAN / role
        for filename in ("smoke.log", "initial.txt", "final.txt", "final.png"):
            shutil.copyfile(directory / filename, directory / ("original-" + filename))
    prepare(resume=True)
    restored = check(run(90, resume=True), resume=True)
    if baseline[-len(restored):] != restored:
        raise SystemExit("Simulation CRC differs after LAN reload")
    for role in ROLES:
        directory = LAN / role
        for original, current in (("saved.txt", "initial.txt"), ("original-final.txt", "final.txt")):
            if (directory / original).read_bytes() != (directory / current).read_bytes():
                raise SystemExit(f"{role}: state differs after LAN reload at {current}")
    print("Both players restored SAVEGAME.NET in new processes and matched the uninterrupted game.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage-only", action="store_true", help="copy the player's data without starting a game")
    parser.add_argument("--game-dir", type=Path, help="copy data from this Yuri’s Revenge installation before testing")
    args = parser.parse_args()
    if args.stage_only or args.game_dir:
        stage_data(args.game_dir or ROOT / "Command & Conquer Red Alert II")
    if not args.stage_only:
        roundtrip()
