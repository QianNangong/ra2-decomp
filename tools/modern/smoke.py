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


def prepare_delete(game_dir: Path) -> Path:
    """Give each run an empty save namespace, even after a previous crash."""
    from stage import EXTENSIONS, FILES, stage
    base = STAGE.parent / 'Delete'
    cache = base / 'Data'
    source = game_dir.resolve()
    if cache.resolve() != cache or source == base or source in base.parents or base in source.parents:
        sys.exit('Delete test data must be separate from the game installation.')
    # Cache independent copies of the large MIX files. Never link the
    # installation, a writable INI, a save, or any executable from the player.
    stage(source, 'Delete/Data')
    target = Path(tempfile.mkdtemp(prefix='delete-', dir=base))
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
        sys.exit('Delete test directory already contains a save.')
    print(f'Isolated delete test and captures: {target}', flush=True)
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


def run(timeout, mode, args):
    exe = STAGE / 'gamemd-modern.exe'
    if not exe.exists() or b'TEST WinMain' not in exe.read_bytes():
        sys.exit('Build the game with /p:RA2GameTests=true before running this test.')
    media = STAGE / 'test_media'
    media.mkdir(exist_ok=True)
    (STAGE / 'test_local.dat').write_bytes(b'L')
    for filename in ('test_local.dat', 'test_fallback.dat', 'test_optional.dat'):
        (media / filename).write_bytes(b'D')
    (media / 'RULESMD.INI').write_bytes(b'!')
    switches = ['-XQ', '-test-' + mode, '-' + args.resolution]
    if mode in ('menus', 'random', 'delete'):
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
    if args.soviet:
        switches.append('-test-soviet')
    if args.skirmish:
        switches.append('-test-skirmish')
    if mode == 'logic':
        archive = (STAGE / 'smoke.sav').read_bytes()
        (STAGE / 'old.sav').write_bytes(b'Old or invalid save')
        (STAGE / 'truncated.sav').write_bytes(archive[:-13])
        corrupt = bytearray(archive)
        corrupt[len(corrupt) // 2] ^= 1
        (STAGE / 'damaged.sav').write_bytes(corrupt)
        (STAGE / 'locked.sav').write_bytes(archive)
        # Keep a valid header and checksums. The invalid side count is
        # encountered only after the game has started replacing the world.
        invalid = bytearray(archive)
        struct.pack_into('<I', invalid, 436, 0xffffffff)
        struct.pack_into('<I', invalid, 24, zlib.crc32(invalid[436:]))
        struct.pack_into('<I', invalid, 432, zlib.crc32(invalid[:432]))
        (STAGE / 'invalid-count.sav').write_bytes(invalid)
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
    startup.lpDesktop = 'RA2GameTest-' + (STAGE.name if mode == 'delete' else str(os.getpid()))
    desktop = user.CreateDesktopW(startup.lpDesktop, None, None, 0, 0x01ff, None)
    if not desktop:
        raise ctypes.WinError(ctypes.get_last_error())
    log_path = STAGE / 'smoke.log'
    if log_path.exists():
        log_path.unlink()
    launched = time.time_ns()
    try:
        child, thread, _, _ = win32process.CreateProcess(
            str(exe), subprocess.list2cmdline([str(exe), *switches]), None, None,
            False, 0, None, str(STAGE), startup)
        thread.Close()
        try:
            if win32event.WaitForSingleObject(child, timeout * 1000) == win32event.WAIT_TIMEOUT:
                print(f'Timeout after {timeout}s')
        finally:
            if win32event.WaitForSingleObject(child, 0) == win32event.WAIT_TIMEOUT:
                win32process.TerminateProcess(child, 124)
                win32event.WaitForSingleObject(child, 5000)
            result = win32process.GetExitCodeProcess(child)
            child.Close()
    finally:
        user.CloseDesktop(desktop)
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
    if log.count('TEST scenario started') > 1:
        sys.exit('Unexpected automatic restart')
    if log.count('TEST menu rendered with gold text') < 2:
        sys.exit('Missing gold button text on the main or single-player menu')
    if 'TEST Bink invalid' in log or (mode == 'movies' and log.count('TEST Bink first frame verified') < 2):
        sys.exit('Bad or missing Bink first frame')
    if mode == 'movies' and log.count('TEST movie completed') < 2:
        sys.exit('The logo and first-run intro did not play to completion.')
    if 'TEST screenshot failed' in log:
        sys.exit('Failed to record the current frame')
    if mode in ('menus', 'random', 'focus', 'delete'):
        dimensions = struct.unpack_from('>II', (STAGE / 'escape.png').read_bytes(), 16)
        if '%dx%d' % dimensions != args.resolution:
            sys.exit(f'Expected {args.resolution}, saw {dimensions}')
        checks += ['TEST Escape layout correct', 'TEST returned from Escape menu', 'TEST continued scenario after menus']
    if mode == 'delete':
        checks += ['TEST private delete directory starts empty', 'TEST isolated Allied autosave verified', 'TEST overwrite and save notice correct',
                   'TEST delete cancelled and list restored', 'TEST last save deleted and Escape restored']
        if any(p.suffix.lower() in ('.sav', '.net') for p in STAGE.iterdir()):
            sys.exit('The last save was not removed by the game.')
        frames = ['save-page', 'save-overwrite', 'save-progress', 'save-notice', 'delete-page', 'delete-confirm',
                  'delete-restored', 'delete-confirm-again', 'delete-returned']
        if args.extended:
            checks += ['TEST two isolated mission saves verified', 'TEST selected save removed and remaining save unchanged']
            frames += ['delete-remaining', 'delete-last-confirm']
        if log.count('TEST popup text visible without background controls') != (6 if args.extended else 5):
            sys.exit('A prompt was missing text, off-center or mixed with underlying controls.')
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
        check(trace, args.skirmish, mode == 'random')
        checks += ['TEST media retry and cancel passed', 'TEST exit confirmation correct', 'TEST shell options correct',
                   'TEST media path with spaces and MIXFILES passed']
        if args.skirmish:
            checks += ['TEST skirmish sliders correct', 'TEST random map dialog returned',
                       'TEST selected map on media and cancelled missing map correct']
            if log.count('TEST lobby flags drawn') < 5:
                sys.exit('A player flag was missing from a lobby frame')
            if log.count('TEST map lists and buttons drawn') < 2 or log.count('TEST lobby settings and buttons drawn') < 5:
                sys.exit('An 800x600 custom map page or skirmish lobby was missing controls')
        if mode == 'random':
            starts = 8 if args.extended else 2
            checks += ['TEST random map preview accepted', f'TEST random map {starts} starts match preview=1']
        if args.skirmish and log.count('TEST map choice visible') != 2:
            sys.exit('Map selection did not complete both cancel and accept paths')
    if mode == 'focus':
        checks.append('TEST focus and movement checks complete')
    if args.skirmish and mode in ('save', 'logic', 'menus', 'random', 'focus'):
        checks.append('TEST skirmish started with one computer')
    if mode == 'logic':
        checks += ['TEST game logic checks complete', 'TEST random map seed name, description and bounds passed',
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
        if (STAGE / 'locked.sav').read_bytes() != archive:
            sys.exit('Failed write changed the previous save')
    if mode == 'save':
        checks.append('TEST save complete')
        state = (STAGE / 'saved.txt').read_text().splitlines()[0]
        print(state)
        if args.soviet and 'SOV' not in state:
            sys.exit('Expected the Soviet campaign')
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
    if result or 'Fault ' in log or not all(marker in log for marker in checks):
        missing = [marker for marker in checks if marker not in log]
        if missing:
            print('Missing test results:', ', '.join(missing))
        sys.exit(1)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--timeout', type=int, default=90)
    parser.add_argument('--mode', choices=('menu', 'movies', 'save', 'load', 'roundtrip', 'logic', 'suite', 'menus', 'random', 'focus', 'delete'), default='menu')
    parser.add_argument('--game-dir', type=Path, default=ROOT / 'Command & Conquer Red Alert II',
                        help='Source of game assets for the isolated delete test')
    parser.add_argument('--evidence', metavar='NAME', help='Preserve frames and logs under Smoke/evidence/NAME or Delete/evidence/NAME')
    scenario = parser.add_mutually_exclusive_group()
    scenario.add_argument('--soviet', action='store_true')
    scenario.add_argument('--skirmish', action='store_true')
    parser.add_argument('--extended', action='store_true')
    parser.add_argument('--borderless', action='store_true')
    parser.add_argument('--resolution', default='640x480', metavar='WIDTHxHEIGHT')
    args = parser.parse_args()
    if args.evidence and not re.fullmatch(r'[a-zA-Z0-9_-]+', args.evidence):
        parser.error('evidence names can only contain letters, digits, hyphens and underscores')
    if args.mode == 'random':
        if args.soviet:
            parser.error('random maps require skirmish')
        args.skirmish = True
    dimensions = re.fullmatch(r'(\d{3,4})x(\d{3,4})', args.resolution)
    if not dimensions or not (640 <= int(dimensions[1]) <= 4096 and 480 <= int(dimensions[2]) <= 4096):
        parser.error('resolution must be WIDTHxHEIGHT between 640x480 and 4096x4096')
    if args.mode == 'delete':
        if args.soviet or args.skirmish:
            parser.error('delete requires the first Allied campaign mission')
        STAGE = prepare_delete(args.game_dir)
    groups = {'roundtrip': ['save', 'load'], 'suite': ['save', 'load', 'logic']}
    for mode in groups.get(args.mode, [args.mode]):
        run(args.timeout, mode, args)
