# SPDX-License-Identifier: MIT
"""Run only the isolated game test target. Its windows use a private test desktop."""
import argparse
import bisect
import ctypes
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import struct
import tempfile
import time
import zlib

import win32process
import win32event

ROOT = Path(__file__).resolve().parents[2]
STAGE = ROOT / 'build' / 'modern' / 'Smoke'


def prepare_isolated(game_dir: Path, suite: str) -> Path:
    """Give each run an empty save namespace, even after a previous crash."""
    from stage import EXTENSIONS, FILES, stage
    if suite not in ('Delete', 'Benchmark'):
        raise ValueError(suite)
    base = STAGE.parent / suite
    cache = base / 'Data'
    source = game_dir.resolve()
    if cache.resolve() != cache or source == base or source in base.parents or base in source.parents:
        sys.exit(f'{suite} test data must be separate from the game installation.')
    # Cache independent copies of the large MIX files. Never link the
    # installation, a writable INI, a save, or any executable from the player.
    stage(source, f'{suite}/Data')
    target = Path(tempfile.mkdtemp(prefix=suite.lower() + '-', dir=base))
    for item in cache.iterdir():
        if not item.is_file() or item.is_symlink():
            continue
        if item.suffix.lower() in EXTENSIONS:
            try:
                os.link(item, target / item.name)
                continue
            except OSError:  # FAT/exFAT
                pass
        elif item.name.lower() not in FILES:
            continue
        shutil.copy2(item, target / item.name)
    for name in ('gamemd-modern.exe', 'gamemd-modern.map'):
        shutil.copy2(STAGE / name, target / name)
    if any(p.suffix.lower() in ('.sav', '.net') for p in target.iterdir()):
        sys.exit(f'{suite} test directory already contains a save.')
    print(f'Isolated {suite.lower()} test and captures: {target}', flush=True)
    return target


def display_fault(log: str):
    fault = re.search(r'Fault \w+ at (\w+), base (\w+)', log)
    if not fault:
        return
    data = (STAGE / 'gamemd-modern.map').read_text(errors='replace')
    symbols = sorted((int(addr, 16), name) for name, addr in
                     re.findall(r'^\s*0001:\w+ +(\S+) +([0-9a-fA-F]{8}) ', data, re.M))
    delta = int(fault[2], 16) - int(re.search(r'Preferred load address is (\w+)', data)[1], 16)
    for raw in [fault[1], *re.findall(r'^  ([0-9a-fA-F]{8})$', log[fault.end():].split('Fault ', 1)[0], re.M)]:
        address = int(raw, 16) - delta
        index = bisect.bisect_right(symbols, (address, '\uffff')) - 1
        if index >= 0 and address - symbols[index][0] < 65536:
            print(f'{address:08x} {symbols[index][1]}+0x{address - symbols[index][0]:x}')


def check_random_frames():
    """Compare every simulation draw up to the matching snapshots, ignoring stack addresses."""
    def frames(trace, snapshot):
        last = int((STAGE / snapshot).read_bytes().splitlines()[0].split()[3])
        return [n for line in (STAGE / trace).read_bytes().splitlines()
                if (n := int(line.split()[0])) < last]

    original = frames('original.rng', 'uninterrupted.txt')
    restored = frames('loaded.rng', 'resumed.txt')
    if original != restored:
        first = next((i for i, pair in enumerate(zip(original, restored)) if pair[0] != pair[1]),
                     min(len(original), len(restored)))
        sys.exit(f'Random draw {first + 1} differs, frames {original[first:first+4]} vs {restored[first:first+4]}')
    if not original:
        sys.exit('Missing simulation random trace')
    print(f'Random calls occurred on the same frames ({len(original)} draws)')


def launch(stage: Path, switches, timeout, desktop_name):
    """Run one Smoke executable on a private, inactive desktop."""
    exe = stage / 'gamemd-modern.exe'
    if not exe.exists() or b'TEST WinMain' not in exe.read_bytes():
        sys.exit('Build the game with /p:RA2GameTests=true before running this test.')
    startup = win32process.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    # The first ShowWindow inherits STARTUPINFO. SW_HIDE also suppresses
    # WM_PAINT in child windows and bypasses the actual menu controls.
    # The private desktop is never activated.
    startup.wShowWindow = 1
    user = ctypes.WinDLL('user32', use_last_error=True)
    user.CreateDesktopW.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_void_p,
                                    ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p]
    user.CreateDesktopW.restype = ctypes.c_void_p
    user.CloseDesktop.argtypes = [ctypes.c_void_p]
    startup.lpDesktop = 'RA2GameTest-' + desktop_name
    desktop = user.CreateDesktopW(startup.lpDesktop, None, None, 0, 0x01ff, None)
    if not desktop:
        raise ctypes.WinError(ctypes.get_last_error())
    log_path = stage / 'smoke.log'
    if log_path.exists():
        log_path.unlink()
    launched = time.time_ns()
    try:
        child, thread, _, _ = win32process.CreateProcess(
            str(exe), subprocess.list2cmdline([str(exe), *switches]), None, None,
            False, 0, None, str(stage), startup)
        thread.Close()
        try:
            deadline = time.monotonic() + timeout
            while win32event.WaitForSingleObject(child, 1000) == win32event.WAIT_TIMEOUT:
                if log_path.exists() and log_path.stat().st_mtime_ns >= launched:
                    # The private test desktop cannot answer an error dialog.
                    status = log_path.read_bytes()
                    if b'\nFault ' in status:
                        print('Test process reported an exception')
                        break
                    if b'TEST unexpected skirmish result' in status:
                        print('Skirmish ended before the requested test frame')
                        break
                    if re.search(rb'TEST offscreen GPU \d+ unavailable', status):
                        print('Requested DXGI adapter unavailable')
                        break
                if time.monotonic() >= deadline:
                    print(f'Timeout after {timeout}s')
                    break
        finally:
            if win32event.WaitForSingleObject(child, 0) == win32event.WAIT_TIMEOUT:
                win32process.TerminateProcess(child, 124)
                win32event.WaitForSingleObject(child, 5000)
            result = win32process.GetExitCodeProcess(child)
            child.Close()
    finally:
        user.CloseDesktop(desktop)
    return result, launched


def run(timeout, mode, args):
    saves = STAGE / 'Saves' / args.edition
    media = STAGE / 'test_media'
    media.mkdir(exist_ok=True)
    (STAGE / 'test_local.dat').write_bytes(b'L')
    for filename in ('test_local.dat', 'test_fallback.dat', 'test_optional.dat'):
        (media / filename).write_bytes(b'D')
    (media / ('RULES.INI' if args.edition == 'RA2' else 'RULESMD.INI')).write_bytes(b'!')
    switches = ['-' + args.edition, '-XQ', '-test-' + mode, '-' + args.resolution]
    if mode in ('menus', 'random', 'delete') or (args.mode == 'random-roundtrip' and mode == 'save'):
        (media / 'test_retry.dat').unlink(missing_ok=True)
        if (STAGE / 'test_missing_map.yrm').exists() or (media / 'test_missing_map.yrm').exists():
            sys.exit('Expected the test_missing_map.yrm fixture to be absent')
        command_path = STAGE / 'test media path' / 'MIXFILES'
        command_path.mkdir(exist_ok=True, parents=True)
        (command_path / 'test_command.dat').write_bytes(b'C')
        switches.extend(('-CD', 'test media path'))
    if not args.borderless:
        switches.append('-WIN')
    if args.extended:
        switches.append('-test-extended')
    if args.reload_autosaves:
        switches.append('-test-reload-autosaves')
    if args.soviet:
        switches.append('-test-soviet')
    if args.tutorial:
        switches.append('-test-tutorial')
    if args.skirmish:
        switches.append('-test-skirmish')
    if args.bridge:
        switches.append('-test-bridge')
    if args.mode == 'random-roundtrip' and mode == 'save':
        switches.append('-test-random')
    if args.mode == 'suite' and args.skirmish and mode == 'save':
        # Keep the idle player alive through both sides of the save comparison.
        # The longer economy tests still use fresh or explicitly requested seeds.
        switches.append('-test-seed=1006')
    if args.mode == 'endurance':
        switches.append('-test-endurance')
        if args.opponent and mode == 'save':
            switches.append(f'-test-opponent={args.opponent}')
        if args.seed is not None and mode == 'save':
            switches.append(f'-test-seed={args.seed}')
    if mode == 'logic':
        archive = (saves / 'smoke.sav').read_bytes()
        (saves / 'old.sav').write_bytes(b'Old or invalid save')
        (saves / 'truncated.sav').write_bytes(archive[:-13])
        corrupt = bytearray(archive)
        corrupt[len(corrupt) // 2] ^= 1
        (saves / 'damaged.sav').write_bytes(corrupt)
        (saves / 'locked.sav').write_bytes(archive)
        # Keep a valid header and checksums. The invalid side count is
        # encountered only after the game has started replacing the world.
        invalid = bytearray(archive)
        struct.pack_into('<I', invalid, 440, 0xffffffff)
        struct.pack_into('<I', invalid, 24, zlib.crc32(invalid[440:]))
        struct.pack_into('<I', invalid, 436, zlib.crc32(invalid[:436]))
        (saves / 'invalid-count.sav').write_bytes(invalid)
    desktop = STAGE.name if mode == 'delete' else str(os.getpid())
    if mode in ('save', 'load'):
        (STAGE / ('original.rng' if mode == 'save' else 'loaded.rng')).unlink(missing_ok=True)
    result, launched = launch(STAGE, switches, timeout, desktop)
    log_path = STAGE / 'smoke.log'
    print(f'Game exited with 0x{result & 0xffffffff:08x}')
    if not log_path.exists():
        sys.exit('No trace from WinMain.')
    log = log_path.read_text(errors='replace')
    (STAGE / f'{mode}.log').write_bytes(log_path.read_bytes())
    if args.evidence:
        target = (STAGE.parent if mode == 'delete' else STAGE) / 'evidence' / args.evidence
        target.mkdir(parents=True, exist_ok=True)
        shutil.copy2(log_path, target / f'{mode}.log')
        if mode in ('menus', 'random') and (STAGE / 'menu-frames.csv').is_file():
            shutil.copy2(STAGE / 'menu-frames.csv', target / 'menu-frames.csv')
        if mode in ('save', 'load'):
            files = (('saved.txt', 'uninterrupted.txt', 'original.rng') if mode == 'save'
                     else ('restored.txt', 'resumed.txt', 'loaded.rng'))
            for name in files:
                file = STAGE / name
                if file.is_file() and file.stat().st_mtime_ns >= launched:
                    shutil.copy2(file, target / name)
        if args.reload_autosaves:
            for report in STAGE.glob('autosave-*.txt'):
                if report.stat().st_mtime_ns >= launched:
                    shutil.copy2(report, target / report.name)
        for frame in STAGE.glob('*.png'):
            if frame.stat().st_mtime_ns >= launched:
                shutil.copy2(frame, target / frame.name)
    print('\n'.join(line for line in log.splitlines() if ('TEST ' in line and 'TEST Escape id=' not in line) or
                    (mode != 'logic' and 'SAVE failed' in line) or 'SAVE missing' in line))
    if result:
        print(log[-800:])
    display_fault(log)
    if result or 'Fault ' in log:
        sys.exit('Game stopped before completing the selected test')
    checks = ['TEST main menu ready', 'TEST main menu button activated', 'TEST color frame presented', 'TEST resource and PCX checks complete']
    if 'TEST scenario started' in log:
        checks.append('TEST edition gameplay passed')
    if args.bridge and log.count(f'TEST bridge {mode} preserved both lanes') != 1:
        sys.exit(f'Expected one repaired bridge with parallel connections during {mode}')
    if log.count('TEST scenario started') > 1:
        sys.exit('Unexpected automatic restart')
    if log.count('TEST menu rendered with gold text') < 2:
        sys.exit('Missing gold button text on the main or single-player menu')
    if 'TEST Bink invalid' in log or (mode == 'movies' and log.count('TEST Bink first frame verified') < 2):
        sys.exit('Bad or missing Bink first frame')
    if mode == 'movies' and 'TEST Bink focus frames' not in log:
        sys.exit('Missing full-screen Bink focus pause and resume test')
    if mode == 'movies' and log.count('TEST movie completed') < 2:
        sys.exit('The logo and first-run intro did not play to completion.')
    if 'TEST screenshot failed' in log:
        sys.exit('Failed to record the current frame')
    if mode in ('menus', 'random', 'focus', 'delete'):
        dimensions = struct.unpack_from('>II', (STAGE / 'escape.png').read_bytes(), 16)
        if '%dx%d' % dimensions != args.resolution:
            sys.exit(f'Expected {args.resolution}, saw {dimensions}')
        checks += ['TEST Escape layout correct', 'TEST returned from Escape menu',
                   'TEST command bar visible after menu', 'TEST continued scenario after menus']
    if mode == 'delete':
        faction = 'Soviet' if args.soviet else 'Allied'
        checks += ['TEST private delete directory starts empty', f'TEST isolated {faction} autosave verified', 'TEST overwrite and save notice correct',
                   'TEST delete cancelled and list restored', 'TEST last save deleted and Escape restored']
        if any(p.suffix.lower() in ('.sav', '.net') for p in saves.iterdir()):
            sys.exit('The last save was not removed by the game.')
        frames = ['save-page', 'save-overwrite', 'save-progress', 'save-notice', 'delete-page', 'delete-confirm',
                  'delete-restored', 'delete-confirm-again', 'delete-returned']
        if args.extended:
            checks += ['TEST two isolated mission saves verified', 'TEST selected save removed and remaining save unchanged']
            frames += ['delete-remaining', 'delete-last-confirm']
        if log.count('TEST popup text visible without background controls') != (6 if args.extended else 5):
            sys.exit('A prompt was missing text, misaligned or mixed with underlying controls.')
        for name in frames:
            path = STAGE / (name + '.png')
            if (not path.is_file() or path.stat().st_mtime_ns < launched or
                    struct.unpack_from('>II', path.read_bytes(), 16) != dimensions):
                sys.exit(f'Missing or incorrectly sized frame: {name}')
    if mode in ('menus', 'random'):
        from menu_trace import check
        trace = STAGE / 'menu-frames.csv'
        if not trace.is_file() or trace.stat().st_mtime_ns < launched:
            sys.exit('Missing Direct2D menu frame trace')
        shell = struct.unpack_from('>II', (STAGE / 'menu.png').read_bytes(), 16)
        if args.mode_toggle:
            if shell != (640, 400):
                sys.exit(f'AllowModeToggle selected {shell} instead of 640x400')
            checks.append('TEST keyboard description gap=')
        check(trace, args.skirmish, mode == 'random', ra2=args.edition == 'RA2',
              compact=shell[0] < 800 or shell[1] < 600, title_loop=args.extended and not args.skirmish)
        checks += ['TEST media retry and cancel passed', 'TEST extras correct', 'TEST exit confirmation correct', 'TEST shell options correct',
                   'TEST media path with spaces and MIXFILES passed']
        if args.skirmish:
            checks += ['TEST skirmish sliders correct', 'TEST skirmish dropdowns correct', 'TEST random map dialog returned',
                       'TEST selected map on media and cancelled missing map correct']
            if log.count('TEST lobby flags drawn') < 5:
                sys.exit('A player flag was missing from a lobby frame')
            if log.count('TEST map lists and buttons drawn') < 2 or log.count('TEST lobby settings and buttons drawn') < 5:
                sys.exit('A custom map page or skirmish lobby was missing controls')
        if mode == 'random':
            starts = 8 if args.extended else 2
            checks += ['TEST random map preview accepted', f'TEST random map {starts} starts match preview=1']
        if args.skirmish and log.count('TEST map choice visible') != 2:
            sys.exit('Map selection did not complete both cancel and accept paths')
    if mode == 'focus':
        checks += ['TEST Bink focus frames', 'TEST local focus held frame', 'TEST DirectSound primary playing before=',
                   'TEST focus and movement checks complete']
    if args.skirmish and mode in ('save', 'logic', 'menus', 'random', 'focus'):
        checks.append('TEST skirmish started with one computer')
    if mode == 'logic':
        checks += ['TEST game logic checks complete', 'TEST random map seed name, description and bounds passed',
                   'TEST edition weapons and incomplete Verses checked',
                   'TEST crate overflow speed=128 firepower=65536 armor=100000 repair=-20',
                   'TEST observer HUD passed', 'TEST edition rule detach checked',
                   'TEST map lighting defaults checked', 'TEST edition cloning and garrison orders checked',
                   'TEST edition submarine and organic weapons checked',
                   'TEST edition bomb frames checked', 'TEST edition spy and cell events checked',
                   'TEST postmortem and magnetic damage states correct', 'TEST transport range and anti-air weapon selection correct',
                   'TEST repair steps, intervals and C4-proof healing correct', 'TEST airborne infantry took damage from InfDeath 9',
                   'TEST primary factory and passenger orders checked', 'TEST overlapping airstrike designations correct',
                   'TEST upgrade capacity, spy satellite and art checked', 'TEST blocked unload and temporal links correct',
                   'TEST rejected damaged saves and preserved existing save',
                   'TEST recovered previous scenario after failed load']
        if 'SAVE missing ' in log or 'SAVE failed at publish hr=80070005' not in log:
            sys.exit('Expected a locked destination, check the save error')
        if (STAGE / 'before-failure.txt').read_bytes() != (STAGE / 'after-failure.txt').read_bytes():
            sys.exit('Failed load changed the current session')
        if (saves / 'locked.sav').read_bytes() != archive:
            sys.exit('Failed write changed the previous save')
    if mode == 'progression':
        missions = re.findall(r'TEST mission \d+ (\w+)\.MAP frame=', log.upper(), re.IGNORECASE)
        side = 'TRN' if args.tutorial else 'SOV' if args.soviet else 'ALL'
        if args.tutorial:
            checks.append('TEST Boot Camp handed off to Allied campaign')
            expected = ['TRN01', 'TRN02', 'ALL01']
        else:
            checks += ['TEST campaign reached final mission', 'TEST score continued']
            if ('TEST score fields misplaced' in log or
                    log.count('TEST score all eight fields drawn') != log.count('TEST score continued ')):
                sys.exit('One or more campaign score screens had missing or misplaced fields')
            expected = [f'{side}{i:02d}' for i in range(1, 13 if args.edition == 'RA2' else 8)]
        print(f'{args.edition} {side} progression: {missions}')
        if len(missions) != len(expected) or any(
                not name.startswith(stem) or name.endswith('MD') != (args.edition == 'YR')
                for name, stem in zip(missions, expected)):
            sys.exit('Unexpected campaign order or length')
        if args.reload_autosaves:
            loaded = re.findall(r'TEST restored autosave (\w+)\.sav at frame 0', log.upper(), re.IGNORECASE)
            if loaded != missions or 'SAVE failed' in log:
                sys.exit(f'Campaign autosave failure, restored {loaded}')
            checkpoint = 360 if args.extended else 60
            for index, mission in enumerate(missions, 1):
                before = STAGE / f'autosave-{index:02d}-original.txt'
                after = STAGE / f'autosave-{index:02d}-replayed.txt'
                for file in (saves / f'{mission}.sav', before, after):
                    if not file.is_file() or file.stat().st_mtime_ns < launched:
                        sys.exit(f'No new campaign file for {mission}: {file.name}')
                expected = before.read_bytes()
                prefix = f'SCENARIO {mission}.MAP FRAME {checkpoint} '.encode()
                if expected[:len(prefix)].upper() != prefix or expected != after.read_bytes():
                    sys.exit(f'{mission} diverged after autosave replay to frame {checkpoint}')
            print(f'{len(loaded)} campaign autosaves restored and replayed through frame {checkpoint}')
    if mode == 'save':
        if args.mode == 'random-roundtrip':
            starts = 8 if args.extended else 2
            checks += ['TEST random map preview accepted', f'TEST random map {starts} starts match preview=1']
        if args.mode == 'endurance':
            if args.opponent:
                checks.append(f'TEST economy frame=7200 ai=1 country={args.opponent} ')
            checks += [f'TEST economy verified at {frame}' for frame in range(900, 7201, 900)]
        if args.extended and args.skirmish and args.mode != 'endurance':
            checks.append('TEST skirmish speed changed after launch')
        checks.append('TEST save complete')
        snapshot = (STAGE / 'saved.txt').read_text().splitlines()
        state = snapshot[0]
        print(state)
        if args.mode == 'endurance':
            if not snapshot[-1].startswith('game seed '):
                sys.exit('Missing endurance game seed')
            actual_seed = int(snapshot[-1].split()[-1])
            print(f'Endurance game seed {actual_seed}')
            if args.seed is not None and args.seed != actual_seed:
                sys.exit(f'Expected seed {args.seed}, got {actual_seed}')
        if not args.skirmish:
            expected = 'TRN01' if args.tutorial else 'SOV01' if args.soviet else 'ALL01'
            name = state.split()[1].upper()
            if not name.startswith(expected) or ('MD.' in name) != (args.edition == 'YR'):
                sys.exit(f'Expected {args.edition} {expected}, got {name}')
    if log.count('TEST screenshot recorded') < (2 if mode in ('save', 'load') else 1):
        sys.exit('Missing frame capture')
    if mode == 'load':
        checks += ['TEST selected smoke.sav through load dialog', 'TEST load resumed']
        for initial, final in [('saved', 'restored'), ('uninterrupted', 'resumed')]:
            original = (STAGE / f'{initial}.txt').read_bytes().splitlines()
            actual = (STAGE / f'{final}.txt').read_bytes().splitlines()
            if actual != original:
                import difflib
                delta = list(difflib.diff_bytes(difflib.unified_diff, original, actual, n=0))
                print(b'\n'.join(delta[:15]).decode(errors='replace'))
                print(f'{initial} vs {final} diverged')
                result = 1
            else:
                print(f'{initial} == {final} ({len(original)} records)')
        if not result and args.mode in ('suite', 'roundtrip', 'random-roundtrip', 'endurance'):
            check_random_frames()
    if result or 'Fault ' in log or not all(marker in log for marker in checks):
        missing = [marker for marker in checks if marker not in log]
        if missing:
            print('Missing test results:', ', '.join(missing))
        sys.exit(1)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--timeout', type=int, default=90)
    parser.add_argument('--edition', choices=('RA2', 'YR'), default='YR')
    parser.add_argument('--mode', choices=('menu', 'movies', 'progression', 'save', 'load', 'roundtrip', 'endurance', 'random-roundtrip', 'logic', 'suite', 'menus', 'random', 'focus', 'delete'), default='menu')
    parser.add_argument('--game-dir', type=Path, default=ROOT / 'Command & Conquer Red Alert II',
                        help='Source of game assets for the isolated delete test')
    parser.add_argument('--evidence', metavar='NAME', help='Preserve frames and logs under Smoke/evidence/NAME or Delete/evidence/NAME')
    scenario = parser.add_mutually_exclusive_group()
    scenario.add_argument('--soviet', action='store_true')
    scenario.add_argument('--tutorial', action='store_true')
    scenario.add_argument('--skirmish', action='store_true')
    scenario.add_argument('--bridge', action='store_true',
                          help='Destroy and repair a bridge in the first RA2 Allied mission and check it after reload')
    parser.add_argument('--opponent', choices=('Americans', 'Russians', 'YuriCountry'),
                        help='Select the AI country in an endurance match')
    parser.add_argument('--seed', type=int, help='Replay an endurance match using the game seed from saved.txt')
    parser.add_argument('--extended', action='store_true')
    parser.add_argument('--mode-toggle', action='store_true', help='test the RA2 640x400 shell in the isolated player')
    parser.add_argument('--reload-autosaves', action='store_true',
                        help='During progression, reload each mission autosave and compare the replayed state')
    parser.add_argument('--borderless', action='store_true')
    parser.add_argument('--resolution', default='640x480', metavar='WIDTHxHEIGHT')
    args = parser.parse_args()
    if args.bridge and (args.edition != 'RA2' or args.mode != 'roundtrip'):
        parser.error('--bridge requires --edition RA2 --mode roundtrip')
    if args.reload_autosaves and args.mode != 'progression':
        parser.error('--reload-autosaves requires --mode progression')
    if args.seed is not None and (args.mode != 'endurance' or not args.seed or not -(2**31) <= args.seed < 2**31):
        parser.error('--seed requires --mode endurance and a nonzero signed 32-bit value')
    if args.evidence and not re.fullmatch(r'[a-zA-Z0-9_-]+', args.evidence):
        parser.error('evidence names can only contain letters, digits, hyphens and underscores')
    if args.tutorial and args.edition != 'RA2':
        parser.error('Boot Camp is available in RA2 only')
    if args.mode in ('random', 'random-roundtrip', 'endurance'):
        if args.soviet or args.tutorial:
            parser.error(f'{args.mode} requires skirmish')
        args.skirmish = True
    dimensions = re.fullmatch(r'(\d{3,4})x(\d{3,4})', args.resolution)
    if not dimensions or not (640 <= int(dimensions[1]) <= 4096 and 480 <= int(dimensions[2]) <= 4096):
        parser.error('resolution must be WIDTHxHEIGHT between 640x480 and 4096x4096')
    if args.opponent and (args.mode != 'endurance' or
                          (args.opponent == 'YuriCountry' and args.edition == 'RA2')):
        parser.error('Select an opponent available in the edition under test and use --mode endurance')
    if args.mode == 'progression' and args.skirmish:
        parser.error('campaign progression requires a campaign')
    if args.mode_toggle:
        if args.edition != 'RA2' or args.mode != 'menus':
            parser.error('--mode-toggle requires --edition RA2 --mode menus')
        config = STAGE / 'RA2.INI'
        if config.is_symlink() or config.resolve().parent != STAGE:
            parser.error('Expected an isolated test configuration')
        previous = config.read_bytes() if config.exists() else None
        try:
            config.write_bytes(b'[Intro]\r\nPlay=no\r\n[Video]\r\nAllowModeToggle=yes\r\n')
            run(args.timeout, 'menus', args)
        finally:
            if previous is None:
                config.unlink(missing_ok=True)
            else:
                config.write_bytes(previous)
        sys.exit(0)
    if args.mode == 'delete':
        if args.tutorial or args.skirmish:
            parser.error('delete requires the first Allied or Soviet campaign mission')
        STAGE = prepare_isolated(args.game_dir, 'Delete')
    groups = {name: ['save', 'load'] for name in ('roundtrip', 'endurance', 'random-roundtrip')}
    groups['suite'] = ['save', 'load', 'logic']
    for mode in groups.get(args.mode, [args.mode]):
        run(args.timeout, mode, args)
