# SPDX-License-Identifier: MIT
"""Restart both game editions from real campaign autosaves on an isolated desktop."""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import tempfile
import zlib

import smoke
from save_test import EDITIONS, EDITION_OFFSET, HEADER_SIZE
from stage import EXTENSIONS, FILES, ROOT

OUTPUT = ROOT / "build/modern/save-dual"
# Campaign order in the original campaign lists, including RA2's training campaign.
CAMPAIGNS = {
    ("RA2", "TRN"): (0, 2),
    ("RA2", "ALL"): (1, 12),
    ("RA2", "SOV"): (2, 12),
    ("YR", "ALL"): (0, 7),
    ("YR", "SOV"): (1, 7),
}
# Stage indexes into the map selection table, separately from the campaign
# ordinal in the save header. The original RA2 factions use different offsets.
LAST_STAGES = {
    ("RA2", "TRN"): (1, 2),
    ("RA2", "ALL"): (12, 13),
    ("RA2", "SOV"): (10, 11),
    ("YR", "ALL"): (5, 6),
    ("YR", "SOV"): (5, 6),
}


def require(ok, message):
    if not ok:
        raise SystemExit(message)


def stage_player(player):
    source = smoke.STAGE
    player.mkdir()
    # Never link or launch anything in Smoke or the player's installation.
    for path in source.iterdir():
        if not path.is_file() or path.is_symlink():
            continue
        if (path.name.lower() in FILES or path.suffix.lower() in EXTENSIONS
                or path.name.lower() == "gamemd-modern.exe"):
            shutil.copy2(path, player / path.name)
    for name in ("gamemd-modern.exe", "ra2.mix", "ra2md.mix", "binkw32.dll"):
        require((player / name).is_file(), f"Stage the dual-edition Smoke target first (missing {name})")
    media = player / "test_media"
    media.mkdir()
    (player / "test_local.dat").write_bytes(b"L")
    for name in ("test_local.dat", "test_fallback.dat", "test_optional.dat"):
        (media / name).write_bytes(b"D")
    for name in ("RULES.INI", "RULESMD.INI"):
        (media / name).write_bytes(b"!")


def run(player, evidence, edition, name, switches, timeout):
    print(f"Running {edition} {name}", flush=True)
    folder = evidence / f"{edition}-{name}"
    folder.mkdir()
    command = ["-" + edition, "-XQ", "-WIN", "-800x600", *switches]
    code, started = smoke.launch(player, command, timeout, f"Campaign-{os.getpid()}")
    for item in player.iterdir():
        if (item.is_file() and item.suffix.lower() in (".png", ".txt", ".log")
                and item.stat().st_mtime_ns >= started):
            shutil.copy2(item, folder / item.name)
    trace = folder / "smoke.log"
    require(trace.is_file(), f"{name}: no new process trace")
    log = trace.read_text(errors="replace")
    require(not code and "Fault " not in log and "SAVE missing " not in log,
            f"{name}: exit 0x{code & 0xffffffff:08x}, see {trace}\n{log[-700:]}")
    for marker in ("TEST WinMain", "TEST resource and PCX checks complete", "TEST edition gameplay passed"):
        require(marker in log, f"{trace}: missing {marker}")
    require(log.count("TEST scenario started") == 1, f"{trace}: expected exactly one launch")
    return log, folder


def generate(player, evidence):
    for edition, side in CAMPAIGNS:
        switches = ["-test-progression"]
        if side == "TRN":
            switches.append("-test-tutorial")
        elif side == "SOV":
            switches.append("-test-soviet")
        log, folder = run(player, evidence, edition, f"generate-{side}", switches, 600)
        end = "Boot Camp handed off" if side == "TRN" else "campaign reached final mission"
        require(end in log, f"Campaign did not finish, see {folder}")
    generated = player / "original-autosaves"
    (player / "Saves").rename(generated)
    return generated


def inspect(path, edition, campaign, number):
    data = path.read_bytes()
    require(len(data) > HEADER_SIZE and data[:8] == b"RA2SAVE\0", f"Invalid save {path}")
    version, size, links, _, crc, mode, group, mission = struct.unpack_from("<5I3i", data, 8)
    actual = struct.unpack_from("<I", data, EDITION_OFFSET)[0]
    require((actual, mode, group, mission) == (EDITIONS[edition], 0, campaign, number),
            f"{path}: unexpected edition, mode, campaign or mission {(actual, mode, group, mission)}")
    require(HEADER_SIZE + size + 4 * links == len(data) and zlib.crc32(data[HEADER_SIZE:]) == crc,
            f"{path}: bad content length or checksum")
    require(zlib.crc32(data[:HEADER_SIZE - 4]) == struct.unpack_from("<I", data, HEADER_SIZE - 4)[0],
            f"{path}: bad header checksum")
    require(data[48:50] == b"[\0", f"{path}: expected a campaign autosave title")
    return version


def catalog(root):
    records, versions = {}, set()
    for (edition, side), (campaign, count) in CAMPAIGNS.items():
        for number in range(1, count + 1):
            pattern = rf"{side}{number:02d}[A-Z]{'MD' if edition == 'YR' else ''}\.sav"
            paths = [p for p in (root / edition).glob("*.sav") if re.fullmatch(pattern, p.name, re.I)]
            require(len(paths) == 1, f"{root / edition}: expected one autosave matching {pattern}")
            path, = paths
            versions.add(inspect(path, edition, campaign, number))
            records[edition, side, number] = path
    require(len(versions) == 1, "The autosaves are from different builds")
    print(f"Verified {len(records)} campaign autosaves in {root}", flush=True)
    return records


def revise(data, offset, value):
    changed = bytearray(data)
    struct.pack_into("<I", changed, offset, value)
    if offset >= HEADER_SIZE:
        struct.pack_into("<I", changed, 24, zlib.crc32(changed[HEADER_SIZE:]))
    struct.pack_into("<I", changed, HEADER_SIZE - 4, zlib.crc32(changed[:HEADER_SIZE - 4]))
    return changed


def snapshot(path, mission):
    line = path.read_bytes().splitlines()[0].decode("ascii")
    match = re.fullmatch(r"scenario (\w+)\.map frame (\d+) player \d+", line, re.I)
    require(match and match[1].upper() == mission.upper(), f"Unexpected restored state in {path}: {line}")
    return int(match[2])


def prepare(player, edition, current, foreign, errors=False):
    active = player / "Saves" / edition
    other = player / "Saves" / ("YR" if edition == "RA2" else "RA2")
    active.mkdir(parents=True)
    other.mkdir()
    good = current.read_bytes()
    wrong = foreign.read_bytes()
    version = struct.unpack_from("<I", good, 8)[0]
    # Preserve a valid header CRC when changing the version. A bad checksum
    # by itself should never satisfy a version rejection test.
    files = {
        player / "legacy.sav": good,
        other / "ignored.sav": good,
        active / "old.sav": wrong,
        active / "truncated.sav": revise(good, 8, version - 1),
        active / "unknown-campaign.sav": revise(good, 32, 0x7fffffff),
    }
    if errors:
        # Validate_Bad_Saves calls the production loader on all three files,
        # then exercises a publishing failure and a rollback after world reset.
        files[active / "damaged.sav"] = good[:-1]
        files[active / "locked.sav"] = good
        # The driver's final fixture is loaded after taking a state snapshot.
        # Keep the full payload valid and disagree only on the mission ordinal.
        files[active / "invalid-count.sav"] = revise(good, 36, 1)
    else:
        # The GUI driver recognizes this name. Leave the bytes untouched.
        files[active / "smoke.sav"] = good
        files[active / "network.sav"] = revise(good, 28, 3)  # GAME_IPX
    for path, data in files.items():
        path.write_bytes(data)
    return {p: (p.stat().st_mtime_ns, zlib.crc32(data)) for p, data in files.items()}


def finish(player, originals, extra):
    actual = set((player / "Saves").rglob("*.sav")) | set(player.glob("*.sav"))
    require(actual == set(originals) | set(extra), f"Unexpected autosaves: {actual ^ (set(originals) | set(extra))}")
    for path, signature in originals.items():
        require((path.stat().st_mtime_ns, zlib.crc32(path.read_bytes())) == signature,
                f"Unrelated save modified: {path}")
    require(not list((player / "Saves").rglob("*.tmp")), "A temporary save was left behind")
    # Only files created by this test in its temporary Player directory.
    for path in actual:
        path.unlink()
    for edition in EDITIONS:
        (player / "Saves" / edition).rmdir()


def transition(player, evidence, records, edition, side):
    group, total = CAMPAIGNS[edition, side]
    other = "YR" if edition == "RA2" else "RA2"
    training = side == "TRN"
    start = records[edition, side, 2 if training else total - 1]
    final = records[edition, "ALL", 1] if training else records[edition, side, total]
    original = prepare(player, edition, start, records[other, "ALL", 2])
    flags = ["-test-load", "-test-progression"]
    if training:
        flags.append("-test-tutorial")
    log, folder = run(player, evidence, edition, f"continue-{start.stem}", flags, 180)
    require("TEST shell load list rows=1 smoke row=0" in log and "TEST selected smoke.sav" in log,
            f"{folder}: wrong directory, edition or version appeared in the load dialog")
    frame = snapshot(folder / "restored.txt", start.stem)
    require(frame == 0, f"{folder}: campaign autosave did not start at frame zero")
    found = re.findall(r"TEST mission \d+ (\w+)\.map frame=\d+ next=.*? stage=(\d+) final=(\d+)", log, re.I)
    require([m.upper() for m, _, _ in found] == [start.stem.upper(), final.stem.upper()],
            f"{folder}: wrong mission sequence {found}")
    require(tuple(int(s) for _, s, _ in found) == LAST_STAGES[edition, side],
            f"{folder}: wrong map selection stages {found}")
    if training:
        require("TEST Boot Camp handed off" in log, f"{folder}: missing Allied handoff")
    else:
        require("TEST score continued 1" in log and "TEST campaign reached final mission" in log,
                f"{folder}: lost victory or score transition")
        require([f for _, _, f in found] == ["0", "1"], f"{folder}: incorrect end-of-campaign flags")
    created = player / "Saves" / edition / final.name
    require(created.is_file(), f"{folder}: missing automatic save {created.name}")
    # Boot Camp continues into ALL01T as its third scenario.
    inspect(created, edition, group, 3 if training else total)
    # Load the new file in yet another process. It must not autosave over itself.
    (player / "Saves" / edition / "smoke.sav").rename(player / "previous.sav")
    original[player / "previous.sav"] = original.pop(player / "Saves" / edition / "smoke.sav")
    created.rename(player / "Saves" / edition / "smoke.sav")
    latest = player / "Saves" / edition / "smoke.sav"
    original[latest] = latest.stat().st_mtime_ns, zlib.crc32(latest.read_bytes())
    log, folder = run(player, evidence, edition, f"reload-{side}-{final.stem}", ["-test-load"], 120)
    require("TEST shell load list rows=1 smoke row=0" in log, f"{folder}: incorrect save list")
    restored = snapshot(folder / "restored.txt", final.stem)
    require(restored == 0, f"{folder}: new campaign save did not start at frame zero")
    require(snapshot(folder / "resumed.txt", final.stem) == restored + 45, f"{folder}: failed to resume")
    finish(player, original, [])
    print(f"{edition} {start.stem} (frame {frame}) -> {final.stem} (frame {restored}) -> +45 frames", flush=True)


def reject(player, evidence, records, edition):
    other = "YR" if edition == "RA2" else "RA2"
    original = prepare(player, edition, records[edition, "ALL", 2], records[other, "ALL", 2], errors=True)
    log, folder = run(player, evidence, edition, "reject", ["-test-logic"], 120)
    require("TEST rejected damaged saves and preserved existing save" in log and
            "TEST recovered previous scenario after failed load" in log,
            f"{folder}: direct loading did not reject the fixtures")
    require((folder / "before-failure.txt").read_bytes() == (folder / "after-failure.txt").read_bytes(),
            f"{folder}: rollback changed the scenario")
    first = player / "Saves" / edition / records[edition, "ALL", 1].name
    inspect(first, edition, CAMPAIGNS[edition, "ALL"][0], 1)
    finish(player, original, [first])
    print(f"{edition} rejected the other edition, wrong format and damaged save, and restored the current game.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--autosaves", type=Path,
                        help="read completed Smoke progression saves from this Saves directory, otherwise generate fresh ones")
    args = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    evidence = Path(tempfile.mkdtemp(prefix="campaign-evidence-", dir=OUTPUT))
    print(f"Campaign test logs and screenshots: {evidence}", flush=True)
    with tempfile.TemporaryDirectory(prefix="campaign-run-", dir=OUTPUT) as temp:
        player = Path(temp) / "Player"
        stage_player(player)
        records = catalog(args.autosaves.resolve() if args.autosaves else generate(player, evidence))
        for edition, side in CAMPAIGNS:
            transition(player, evidence, records, edition, side)
        for edition in EDITIONS:
            reject(player, evidence, records, edition)
    print("Both game editions passed the campaign restart and rejection checks.")


if __name__ == "__main__":
    main()
