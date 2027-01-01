# SPDX-License-Identifier: MIT
"""Test LAN save/reload, the lobby or co-op campaigns on two private desktops."""
import argparse
import configparser
import ctypes
import os
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import time

import win32event
import win32process

from stage import ROOT, stage

LAN = ROOT / "build/modern/Lan"
EXE = LAN / "bin/gamemd-modern.exe"
ROLES = ("host", "guest")
EDITIONS = {"RA2": 1, "YR": 2}
CAMPAIGN_LENGTHS = {"RA2": (5, 5, 5, 5, 5), "YR": (3, 3, 3, 1)}


def stage_data(game_dir):
    source = game_dir.resolve()
    if source == LAN or LAN in source.parents or source in LAN.parents:
        raise SystemExit("Use an installation separate from the LAN test directories")
    for role in ROLES:
        directory = LAN / role
        if directory.resolve() != directory:
            raise SystemExit("A dedicated local LAN test directory is required")
        stage(source, f"Lan/{role}")


def prepare(edition, resume=False, coop=0, lobby=False):
    binary = EXE.read_bytes() if EXE.is_file() else b""
    if b"TEST LAN private desktop" not in binary:
        raise SystemExit("Build Release Win32 with /p:RA2GameTests=true /p:RA2LanTests=true first")
    for role in ROLES:
        directory = LAN / role
        if directory.resolve() != directory or not (directory / "ra2.mix").exists():
            raise SystemExit(f"Stage an independent copy of the game with --stage-only first ({role})")
        network = directory / "Saves" / edition / "SAVEGAME.NET"
        if network.resolve() != network:
            raise SystemExit(f"Expected an isolated network save for {role}")
        if resume:
            if not network.is_file() or not (directory / "saved.txt").is_file():
                raise SystemExit(f"Missing synchronized network save for {role}")
            with network.open("rb") as stream:
                header = stream.read(440)
            if (len(header) != 440 or header[:8] != b"RA2SAVE\0"
                    or struct.unpack_from("<I", header, 432)[0] != EDITIONS[edition]):
                raise SystemExit(f"Wrong save edition for {role}, expected {edition}")
        elif not coop and not lobby:
            network.unlink(missing_ok=True)
            (directory / "saved.txt").unlink(missing_ok=True)
        cleanup = ["smoke.log", "synchronized", "exit"]
        if not coop:
            cleanup.extend(("initial.txt", "final.txt", "final.png"))
        if lobby:
            cleanup.extend(f"lobby-{name}.png" for name in ("list", "first", "before", "room", "map", "escape"))
        for filename in cleanup:
            (directory / filename).unlink(missing_ok=True)
        target = directory / "gamemd-lan-test.exe"
        if target.resolve() != target or target.is_symlink():
            raise SystemExit("Expected a local test executable")
        # Windows can keep the previous process's image mapped briefly after exit.
        # Reuse only an exact match, including across the RA2 and YR rounds.
        if not target.is_file() or target.read_bytes() != binary:
            shutil.copyfile(EXE, target)


def run(edition, timeout, resume=False, coop=0, lobby=False):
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
            switches = ["-" + edition, "-XQ", "-WIN", "-800x600",
                        "-test-lan-lobby" if lobby else "-test-skirmish",
                        f"-test-lan-{role}", f"-test-port={port}"]
            if resume:
                switches.append("-test-lan-resume")
            if coop:
                switches.append(f"-test-lan-coop={int(coop)}")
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


def check_focus(logs):
    guest = logs["guest"]
    updates = re.findall(r"^TEST LAN focus received (\w+) in background$", guest, re.M)
    if updates != ["host", "map"]:
        raise SystemExit("The background guest must discover the room and receive the new map")
    # The guest must exchange packets both ways within each interval. The
    # foreground host must have heard a newer guest frame before sending the
    # last host frame received by the guest. No clock synchronization needed.
    host = [(int(local), int(remote)) for local, remote in
            re.findall(r"^TEST LAN peer frame (\d+) received (\d+)$", logs["host"], re.M)]
    spans = re.findall(r"^TEST LAN focus (\w+) frames (\d+) (\d+) peer (\d+) (\d+)$", guest, re.M)
    resumed = re.findall(r"^TEST LAN focus resumed at frame (\d+)$", guest, re.M)
    if [s[0] for s in spans] != ["inactive", "minimized", "manual"] or len(resumed) != 1:
        raise SystemExit("Expected two uninterrupted focus changes and one manual multiplayer Esc menu")
    previous = 0
    for mode, start, end, peer_start, peer_end in spans:
        first, last, before, after = map(int, (start, end, peer_start, peer_end))
        if (first <= previous or last - first < 24 or after - before < 12 or
                not any(before < local <= after and first < remote < last for local, remote in host)):
            raise SystemExit(f"Missing two-way frame exchange while {mode} at {first} to {last}")
        previous = last
    image = LAN / "guest" / "lobby-escape.png"
    if int(resumed[0]) < previous or not image.is_file() or not image.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"):
        raise SystemExit("Missing manual multiplayer Esc menu capture or resume")


def check(edition, codes, resume=False, lobby=False):
    traces = []
    logs = {}
    settings = []
    deployments = {}
    deployment_pattern = re.compile(r"^TEST LAN queued deployment (\d+) at frame (\d+)$", re.M)
    early = None if lobby else ("host" if edition == "RA2" else "guest")
    ok = True
    for role in ROLES:
        path = LAN / role / "smoke.log"
        log = path.read_text(errors="replace") if path.exists() else ""
        print(f"{edition} {role}: exit 0x{codes[role]:08x}")
        logs[role] = log
        print("\n".join(line for line in log.splitlines() if line.startswith("TEST LAN")
                        and not (lobby and line.startswith(("TEST LAN crc ", "TEST LAN peer frame ")))))
        action = "TEST LAN loaded at frame" if resume else "TEST LAN saved at frame"
        if lobby:
            action = "TEST LAN joined through lobby after map change"
        if codes[role] or "Fault " in log or action not in log or any(marker not in log for marker in (
                f"edition {edition}", "TEST LAN joined", "TEST scenario started",
                "TEST LAN shroud exclusions checked", "TEST LAN synchronized", "TEST LAN shutdown complete")):
            print(log[-900:])
            ok = False
        traces.append(re.findall(r"^TEST LAN frame .*", log, re.M))
        if lobby:
            settings.extend(re.findall(r"TEST LAN joined through lobby after map change: (\S+) guest country (\d+)", log))
        deployments[role] = deployment_pattern.findall(log)
    if not ok:
        raise SystemExit("Both games must start, synchronize and close cleanly")
    if lobby and (len(settings) != 2 or settings[0] != settings[1]):
        raise SystemExit(f"The selected map or guest country differs: {settings}")
    if lobby:
        for role, log in logs.items():
            if "TEST LAN shared lobby ID 4c414e31" not in log:
                raise SystemExit(f"{role}: missing the simultaneous startup check")
            if "TEST LAN crate blocks the yard" not in log:
                raise SystemExit(f"{role}: starting yard footprint was not checked")
        check_focus(logs)
        crcs = [re.findall(r"^TEST LAN crc (\d+) ([0-9a-f]{8})$", logs[role], re.M) for role in ROLES]
        if crcs[0] != crcs[1] or [int(frame) for frame, _ in crcs[0]] != list(range(1, 210)):
            raise SystemExit("Expected matching simulation CRCs for LAN frames 1 through 209")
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
        expected = 25 if lobby and index == 0 else 45
        if role == early:
            expected = 10 if index == 0 else 15
            if resume:
                # The saved vehicle must finish deploying without resending the order.
                if deployments[role]:
                    raise SystemExit(f"{role}: repeated a deployment issued before saving")
                before = (LAN / role / "original-initial.txt").read_bytes().splitlines()
                original = (LAN / role / "original-smoke.log").read_text(errors="replace")
                deployments[role] = deployment_pattern.findall(original)
        if len(deployments[role]) != 1 or int(deployments[role][0][1]) != expected:
            raise SystemExit(f"{role}: expected one local deployment")
        unit = b"vehicle " + deployments[role][0][0].encode() + b" house " + local + b" "
        if not any(row.startswith(unit) for row in before) or any(row.startswith(unit) for row in after):
            raise SystemExit(f"{role}: the original construction vehicle was not deployed")
        def buildings(rows):
            return sum(row.startswith(b"building ") and b" house " + local + b" " in row for row in rows)
        if buildings(after) != buildings(before) + 1:
            raise SystemExit(f"{role}: expected one new construction yard")
    print(f"Two native LAN clients reached frame {210 if lobby else 150} on the same map and exited cleanly.")
    return traces[0]


def lobby_game(edition):
    prepare(edition, lobby=True)
    codes = run(edition, 90, lobby=True)
    for role in ROLES:
        source = LAN / role
        folder = LAN / "lobby" / edition / role
        if folder.resolve() != folder:
            raise SystemExit("Expected a dedicated local lobby evidence directory")
        folder.mkdir(parents=True, exist_ok=True)
        for item in [*source.glob("lobby-*.png"), source / "smoke.log", source / "final.png",
                     source / "initial.txt", source / "final.txt"]:
            target = folder / item.name
            if item.is_file() and item.resolve() == item and target.resolve() == target:
                shutil.copyfile(item, target)
    check(edition, codes, lobby=True)


def roundtrip(edition):
    # The same two installations run both modes. Root-level legacy data and
    # the other mode's network save must survive the entire round trip.
    other = "YR" if edition == "RA2" else "RA2"
    untouched = [LAN / role / file for role in ROLES for file in (
        Path("SAVEGAME.NET"), Path("Saves", other, "SAVEGAME.NET"))]
    before = {p: p.stat().st_mtime_ns if p.exists() else None for p in untouched}
    prepare(edition)
    baseline = check(edition, run(edition, 90))
    for role in ROLES:
        directory = LAN / role
        for filename in ("smoke.log", "initial.txt", "final.txt", "final.png"):
            shutil.copyfile(directory / filename, directory / ("original-" + filename))
    prepare(edition, resume=True)
    restored = check(edition, run(edition, 90, resume=True), resume=True)
    if baseline[-len(restored):] != restored:
        raise SystemExit("Simulation CRC differs after LAN reload")
    for role in ROLES:
        directory = LAN / role
        for original, current in (("saved.txt", "initial.txt"), ("original-final.txt", "final.txt")):
            if (directory / original).read_bytes() != (directory / current).read_bytes():
                raise SystemExit(f"{role}: state differs after LAN reload at {current}")
    for p, stamp in before.items():
        if (p.stat().st_mtime_ns if p.exists() else None) != stamp:
            raise SystemExit(f"Unrelated network save changed: {p}")
    print(f"{edition}: both players restored SAVEGAME.NET and matched the uninterrupted game.")


def coop_checkpoint(path, role, edition, campaign, maps):
    ini = configparser.ConfigParser(interpolation=None)
    with path.open(encoding="latin-1") as stream:
        ini.read_file(stream)
    section = ini["HostGuest" if role == "host" else "GuestHost"]
    if (section.getint("GameEdition") != EDITIONS[edition] or section.getint("CampaignType") != campaign - 1
            or section.getint("CurrentMap") != len(maps) - 1 or section.getint("Time", 0) <= 0):
        raise SystemExit(f"{path}: expected the last playable mission in this campaign")
    for stage, filename in enumerate(maps, 1):
        if section[f"Map{stage}"].upper() + ".MAP" != filename.upper():
            raise SystemExit(f"{path}: checkpoint has the wrong map in stage {stage}")
    # Each peer stores its own player first. Elapsed time is measured locally.
    players = [tuple(section[f"{key}{index}"] for key in ("House", "Color", "Kills", "Lost", "Built", "Score"))
               for index in (1, 2)]
    return players if role == "host" else players[::-1]


def check_coop(edition, campaign, codes, directories):
    maps = []
    traces = []
    checkpoints = []
    reports = []
    for role in ROLES:
        directory = directories[role]
        log = (directory / "smoke.log").read_text(errors="replace")
        prefix = f"{edition} campaign {campaign} {role}"
        description = re.search(r"TEST LAN campaign (\d+) of (\d+) stages (\d+) difficulty (\S+)", log)
        if (codes[role] or "Fault " in log or "TEST LAN co-op failed" in log or not description
                or any(marker not in log for marker in (f"edition {edition}", "TEST LAN joined", "TEST scenario started",
                                                       "TEST LAN synchronized", "TEST LAN shutdown complete"))):
            print("\n".join(line for line in log.splitlines() if "TEST LAN" in line)[-1600:])
            print(log[-600:])
            raise SystemExit(f"{prefix}: incomplete or invalid co-op session (exit 0x{codes[role]:08x})")
        number, total, stages = map(int, description.groups()[:3])
        if (number != campaign or total != len(CAMPAIGN_LENGTHS[edition])
                or stages != CAMPAIGN_LENGTHS[edition][campaign - 1]):
            raise SystemExit(f"{prefix}: unexpected stock campaign definition")
        rounds = re.findall(r"TEST LAN coop round (\d+) of (\d+) map (\S+) ai (\d+) limit (\d+) speed (\d+)", log)
        if len(rounds) != stages or any(int(row[0]) != i or int(row[1]) != stages or int(row[3]) < 1
                                        for i, row in enumerate(rounds, 1)):
            raise SystemExit(f"{prefix}: missing or out-of-order scenario")
        maps = [row[2] for row in rounds]
        frames = re.findall(r"TEST LAN coop frame (\d+):(\d+) crc ([0-9a-fA-F]+) houses (\d+) units (\d+) buildings (\d+)", log)
        expected = [(stage, tick) for stage in range(1, stages + 1) for tick in range(0 if stage == 1 else 15, 61, 15)]
        if [(int(row[0]), int(row[1])) for row in frames] != expected:
            raise SystemExit(f"{prefix}: incomplete simulation trace")
        clicks = re.findall(r"TEST LAN score click (\d+) stage (\d+)", log)
        if (clicks != [("3014", str(i)) for i in range(1, stages + 1)] + [("3015", str(stages))]
                or f"TEST LAN campaign complete {stages}" not in log):
            raise SystemExit(f"{prefix}: the per-mission or final results screen did not complete")
        traces.append(frames)
        reports.append(re.findall(r"TEST LAN (?:coop (?:round|slot|house)|score status) [^\r\n]+", log))
        if stages > 1:
            checkpoints.append(coop_checkpoint(directory / "coopsave.ini", role, edition, campaign, maps))
    if traces[0] != traces[1] or reports[0] != reports[1] or (checkpoints and checkpoints[0] != checkpoints[1]):
        raise SystemExit(f"{edition} campaign {campaign}: different map, simulation, AI roster, difficulty or progress")
    for stage, filename in enumerate(maps, 1):
        state = [(directories[role] / f"coop-{stage:02}.txt").read_bytes().splitlines() for role in ROLES]
        header = f"scenario {filename} frame 60 player ".encode("ascii")
        if (not all(rows and rows[0].startswith(header) for rows in state)
                or state[0][0] == state[1][0] or state[0][1:] != state[1][1:]):
            raise SystemExit(f"{filename}: expected separate players and identical world snapshots")
    print(f"{edition} co-op {campaign}: {' -> '.join(maps)} matched through the final results screen.", flush=True)


def cooperative(edition, campaign):
    # Do not modify ordinary network saves, root-level legacy files, or the other edition's progress.
    other = "YR" if edition == "RA2" else "RA2"
    untouched = [LAN / role / item for role in ROLES for item in (
        Path("coopsave.ini"), Path("SAVEGAME.NET"), Path("Saves", other, "coopsave.ini"),
        Path("Saves", other, "SAVEGAME.NET"), Path("Saves", edition, "SAVEGAME.NET"))]
    before = {p: p.stat().st_mtime_ns if p.exists() else None for p in untouched}
    progress = {role: LAN / role / "Saves" / edition / "coopsave.ini" for role in ROLES}
    previous = {role: p.stat().st_mtime_ns if p.exists() else None for role, p in progress.items()}
    stages = CAMPAIGN_LENGTHS[edition][campaign - 1]
    prepare(edition, coop=campaign)
    print(f"Running {edition} co-op {campaign} on two loopback clients", flush=True)
    codes = run(edition, 180, coop=campaign)
    directories = {}
    for role in ROLES:
        source = LAN / role
        dest = LAN / "coop" / edition / str(campaign) / role
        if dest.resolve() != dest:
            raise SystemExit(f"Expected a local evidence directory: {dest}")
        dest.mkdir(parents=True, exist_ok=True)
        directories[role] = dest
        log = source / "smoke.log"
        if not log.is_file():
            raise SystemExit(f"{edition} {role}: no test log (exit 0x{codes[role]:08x})")
        artifacts = [log]
        if stages > 1:
            artifacts.append(progress[role])
        for stage in range(1, stages + 1):
            name = f"coop-{stage:02}"
            artifacts.extend((source / (name + ".txt"), source / (name + "-score.png")))
            if stage == stages:
                artifacts.append(source / (name + "-end.png"))
        for path in artifacts:
            if not path.is_file():
                print(log.read_text(errors="replace")[-1200:])
                raise SystemExit(f"{edition} {role}: missing test output {path.name}")
            target = dest / path.name
            if path.resolve() != path or target.resolve() != target:
                raise SystemExit("Expected local co-op test output")
            shutil.copyfile(path, target)
    for path, stamp in before.items():
        if (path.stat().st_mtime_ns if path.exists() else None) != stamp:
            raise SystemExit(f"Unrelated game data changed: {path}")
    check_coop(edition, campaign, codes, directories)
    for role, path in progress.items():
        changed = (path.stat().st_mtime_ns if path.exists() else None) != previous[role]
        if changed != (stages > 1):
            raise SystemExit(f"{role}: unexpected co-op checkpoint change for a {stages}-mission campaign")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage-only", action="store_true", help="copy the player's data without starting a game")
    parser.add_argument("--edition", type=str.upper, choices=("RA2", "YR", "BOTH"), default="BOTH",
                        help="test RA2, Yuri's Revenge, or both in sequence (default)")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--lobby", action="store_true",
                      help="use the network menu to host, discover, rejoin, change map, accept and play over loopback")
    mode.add_argument("--coop", action="store_true",
                      help="run the stock co-op campaigns, signaling victory at frame 60 of each mission")
    parser.add_argument("--campaign", type=int, help="with --coop, select one campaign by its one-based number")
    parser.add_argument("--game-dir", type=Path, help="copy data from the RA2 and Yuri's Revenge installation before testing")
    args = parser.parse_args()
    editions = EDITIONS if args.edition == "BOTH" else (args.edition,)
    if args.campaign is not None and (not args.coop or not 1 <= args.campaign <= min(len(CAMPAIGN_LENGTHS[e]) for e in editions)):
        parser.error("--campaign requires --coop and a valid campaign number in every selected edition")
    if args.stage_only or args.game_dir:
        stage_data(args.game_dir or ROOT / "Command & Conquer Red Alert II")
    if not args.stage_only:
        for edition in editions:
            if args.lobby:
                lobby_game(edition)
            elif args.coop:
                for number in ((args.campaign,) if args.campaign else range(1, len(CAMPAIGN_LENGTHS[edition]) + 1)):
                    cooperative(edition, number)
            else:
                roundtrip(edition)
