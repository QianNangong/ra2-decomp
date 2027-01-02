# SPDX-License-Identifier: MIT
"""Reproduce skirmish timings with the instrumented Win32 build on a private desktop."""
import argparse
import csv
from pathlib import Path
import re
import struct
import sys

import smoke


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', type=Path, default=smoke.ROOT / 'Command & Conquer Red Alert II')
    parser.add_argument('--edition', choices=('RA2', 'YR'), default='RA2')
    parser.add_argument('--resolution', default='1920x1080')
    parser.add_argument('--borderless', action='store_true')
    parser.add_argument('--offscreen-adapter', type=int, metavar='INDEX',
                        help='Render to a native-size Direct2D surface on this DXGI adapter, omitting window presentation')
    parser.add_argument('--scenario', choices=('idle', 'deploy', 'contact'), default='idle',
                        help='Leave units alone, deploy the MCV, or drive it towards the Soviet start')
    parser.add_argument('--map', help='Map filename, e.g. MP02T2.MAP. Defaults to MP02T2 in RA2 and the first map in YR')
    parser.add_argument('--opponents', type=int, default=1, choices=range(1, 8),
                        help='Hard opponents. Extra slots use random countries on a map with enough starts')
    parser.add_argument('--frames', type=int, default=3200)
    parser.add_argument('--order', type=int, default=160, help='Frame at which to issue the MCV order')
    parser.add_argument('--target', type=int, nargs=2, metavar=('X', 'Y'),
                        help='Move to this cell instead of the enemy start in the contact scenario')
    parser.add_argument('--units', type=int, default=10, help='Starting unit slider, clamped by the map rules')
    parser.add_argument('--seed', type=int, default=1006)
    parser.add_argument('--speed', type=int, default=6, choices=range(1, 7))
    parser.add_argument('--stay', action='store_true', help='Keep the camera at home during the contact test')
    parser.add_argument('--pan', action='store_true', help='Scroll the tactical view horizontally')
    parser.add_argument('--shake', action='store_true', help='Repeat a deterministic screen shake sequence')
    parser.add_argument('--toolbar', action='store_true', help='Open, close and hover over the command bar')
    parser.add_argument('--hover', action='store_true', help='Move only the in-game cursor')
    parser.add_argument('--score', choices=('early', 'late'), help='Show results and click during or after the reveal')
    parser.add_argument('--score-stress', action='store_true',
                        help='Delay each score text paint for 1 ms during the first three seconds of the reveal')
    parser.add_argument('--detail', action='store_true', help='Count and time individual sprite and voxel draws')
    parser.add_argument('--verify', action='store_true', help='Compare retained pixels and uploads against full copies')
    parser.add_argument('--trace', action='store_true', help='Also write the player build timing log')
    parser.add_argument('--timeout', type=int, default=420)
    args = parser.parse_args()
    size = re.fullmatch(r'(\d{3,4})x(\d{3,4})', args.resolution)
    if not size or not (640 <= int(size[1]) <= 4096 and 480 <= int(size[2]) <= 4096):
        parser.error('Use WIDTHxHEIGHT from 640x480 to 4096x4096')
    if args.offscreen_adapter is not None and not 0 <= args.offscreen_adapter < 256:
        parser.error('Use a nonnegative DXGI adapter index below 256')
    if args.map and not re.fullmatch(r'[\w.-]{1,120}', args.map):
        parser.error('Use a map filename without a path')
    if not 25 < args.frames <= 1000000 or args.timeout <= 0:
        parser.error('Use 26 to 1000000 frames and a positive timeout')
    if args.scenario != 'idle' and not 0 <= args.order < args.frames:
        parser.error('The order frame must be within the match')
    if args.score_stress and not args.score:
        parser.error('Use --score-stress with --score early or --score late')
    if args.target and (args.scenario != 'contact' or not all(0 <= n < 512 for n in args.target)):
        parser.error('Use --target X Y with --scenario contact and map coordinates from 0 to 511')
    if not 0 <= args.units <= 255:
        parser.error('Use a starting unit slider value from 0 to 255')
    if not 0 < args.seed <= 2147483647:
        parser.error('Use a positive signed 32-bit seed')
    return args


def start(args, target):
    width, height = args.resolution.split('x')
    ini = target / ('RA2.INI' if args.edition == 'RA2' else 'RA2MD.INI')
    ini.write_text(f"""[Intro]
Play=no
[Options]
GameSpeed=0
[Video]
AllowHiResModes=yes
ScreenWidth={width}
ScreenHeight={height}
[MultiPlayer]
Name=Test
Side=Americans
Color=2
GameMode=1
[Skirmish]
GameMode=1
ScenIndex=0
GameSpeed=0
Credits=10000
UnitCount={args.units}
ShortGame=yes
SuperWeaponsAllowed=yes
BuildOffAlly=yes
MCVRepacks=yes
CratesAppear=yes
""", encoding='ascii')
    flags = ['-' + args.edition, '-' + args.resolution, '-test-perf', '-test-skirmish',
             '-test-opponent=Russians', f'-test-players={args.opponents + 1}', f'-test-frames={args.frames}', f'-test-speed={args.speed}',
             f'-test-seed={args.seed}', f'-test-order={args.order}']
    if args.offscreen_adapter is not None:
        flags.append(f'-test-gpu={args.offscreen_adapter}')
    if not args.borderless:
        flags.append('-win')
    if args.scenario != 'idle':
        flags.append('-test-' + args.scenario)
    if args.target:
        flags.append(f'-test-target={args.target[0]}x{args.target[1]}')
    if args.map:
        flags.append('-test-map=' + args.map)
    if args.score == 'early':
        flags.append('-test-early')
    if args.score_stress:
        flags.append('-test-slowpaint')
    if args.trace:
        flags.append('-PERFLOG')
    flags.extend('-test-' + key for key in ('pan', 'stay', 'hover', 'shake', 'toolbar', 'score', 'detail', 'verify') if getattr(args, key))
    print(' '.join(flags), flush=True)
    rc, _ = smoke.launch(target, flags, args.timeout, target.name)
    log = (target / 'smoke.log').read_text(encoding='utf8', errors='replace')
    for line in log.splitlines():
        if line.startswith(('TEST perf', 'TEST benchmark setup', 'TEST sidebar', 'TEST pixel', 'TEST stale', 'TEST end sequence', 'TEST score', 'TEST offscreen', 'TEST GPU')):
            print(line)
    if rc or 'TEST performance finished' not in log or 'TEST perf map=' not in log or 'TEST stale' in log:
        sys.exit(f'Test failed (exit {rc}). See {target / "smoke.log"}')
    if args.offscreen_adapter is not None:
        check = re.search(r'TEST GPU check passed readbacks=(\d+)', log)
        if not check or f'TEST offscreen GPU {args.offscreen_adapter}:' not in log:
            sys.exit('Offscreen GPU test failed or the test executable lacks adapter selection')
        if args.verify and not int(check[1]):
            sys.exit('No offscreen pixel comparisons')
    if args.verify:
        # The US sidebar reserves 227 pixels above and 33 below the button rows.
        rows = (int(height) - 260) // 50
        if f'TEST sidebar rows={rows} buttons_per_tab={rows * 2} tabs=4' not in log:
            sys.exit(f'Missing or invalid build tabs for {width}x{height}')
        checks = re.search(r'pixel comparison passed cpu=[1-9]\d* uploads=[1-9]\d* bars=[1-9]\d* restored=(\d+) repaints=[1-9]\d*', log)
        if not checks:
            sys.exit('No successful pixel comparisons')
        if args.shake and args.frames >= 60 and not int(checks[1]):
            sys.exit('No command bar checks after camera shake')
    if args.pan:
        movement = re.search(r'TEST perf scroll .*camera=(\d+)', log)
        if not movement:
            sys.exit('Missing camera measurements. Rebuild the test executable.')
        if int(movement[1]) < args.frames // 2:
            print('Camera moved on fewer than half the frames. Try a larger map or a different spawn for sustained scrolling.')
    if args.scenario == 'contact' and 'TEST perf ordered MCV' not in log:
        sys.exit('Missing move order')
    if args.scenario == 'deploy' and 'TEST perf deployment ordered' not in log:
        sys.exit('Missing deployment order')
    if args.score or (target / 'scores.csv').is_file():
        revealed = re.search(r'TEST score text paints=(\d+) timers=(\d+) empty=(\d+)', log)
        if not revealed or not int(revealed[1]) or not int(revealed[2]) or int(revealed[3]):
            sys.exit('Score animation did not run or empty fields still received timer events')
        if args.score_stress and not re.search(r'TEST score text .*delayed=[1-9]\d*', log):
            sys.exit('No delayed scoreboard paints. Rebuild the test executable.')
    if args.trace:
        timing = target / (args.edition + '-frames.log')
        if not timing.is_file():
            sys.exit('Missing player timing log')
        if args.score and 'score enter_ms=' not in timing.read_text(errors='replace'):
            sys.exit('Missing scoreboard timings')


def report(args, target):
    keys = ['pixels', 'uploads', 'ui', 'objects', 'background', 'composite', 'upload', 'draw', 'logic']
    if args.detail:
        keys += ['sprites', 'sprite_ms', 'voxels', 'voxel_ms', 'shadows', 'shadow_ms', 'bitmap_ms', 'rle_ms']
    sums = dict.fromkeys(keys, 0.0)
    times = []
    presents = count = 0
    hit = moved = False
    with (target / 'frames.csv').open(newline='') as f:
        for row in csv.DictReader(f):
            if int(row['frame']) != count:
                sys.exit(f'Nonconsecutive frame at {count}')
            if count == 0:
                initial_hp = int(row['hp'])
                start = row['x'], row['y']
            if args.scenario == 'contact' and int(row['hp']) and start != (row['x'], row['y']):
                moved = True
            if args.scenario == 'contact' and not hit and int(row['hp']) < initial_hp:
                hit = True
                print(f"First MCV damage at frame {row['frame']}, cell ({int(row['x']) // 256},{int(row['y']) // 256})")
            count += 1
            # The game records the intentional result speech wait separately.
            if count <= 25:
                continue
            times.append(float(row['ms']))
            presents += int(row['presents'])
            for key in keys:
                sums[key] += float(row[key])
    if not times or not presents or (count != args.frames and not (target / 'scores.csv').exists()):
        sys.exit(f'Unexpected match length {count} or no display updates')
    if args.scenario == 'contact' and not moved:
        print('MCV never moved. Check the target and order time before using this run to assess contact.')
    if args.verify and count == args.frames:
        # Sidebar rows alone would miss a fallback to a narrower video mode.
        with (target / 'battle.png').open('rb') as image:
            header = image.read(24)
        expected = tuple(map(int, args.resolution.split('x')))
        if len(header) != 24 or header[:4] != b'\x89PNG' or struct.unpack('>II', header[16:]) != expected:
            sys.exit(f'Battle capture does not match the requested {args.resolution}')
    times.sort()
    total = sum(times)
    n = len(times)
    output = 'offscreen draws' if args.offscreen_adapter is not None else 'D2D presents'
    print(f'{n} game frames after warmup, {1000*n/total:.1f} frames/s, {1000*presents/total:.1f} {output}/s')
    print(f'Mean {total/n:.3f} ms, p95 {times[int(.95*(n-1))]:.3f}, p99 {times[int(.99*(n-1))]:.3f}, max {times[-1]:.3f}')
    for key in keys:
        print(f'  {key:12} {sums[key]/n:.4f} per frame')
    if args.verify or args.detail:
        print('Diagnostic work is included in the timings. Re-run without --verify and --detail to measure throughput.')
    if args.score or (target / 'scores.csv').is_file():
        with (target / 'scores.csv').open(newline='') as f:
            events = list(csv.reader(f))
        phases = {name: float(t) for name, t, _ in events if name != 'present'}
        if not {'init', 'ready', 'click', 'exit', 'closed'} <= phases.keys():
            sys.exit('Incomplete score dialog test')
        count = sum(row[0] == 'present' for row in events)
        ready, click = phases['ready'], phases['click']
        updates = [float(t) for name, t, _ in events if name == 'present' and ready <= float(t) < click]
        print(f"Scoreboard {count} {output}, click to handler {phases['exit']-click:.1f} ms, "
              f"click to closed {phases['closed']-click:.1f} ms")
        if args.score_stress:
            # A late click can leave an already finished table idle. Count
            # gaps only during the simulated load and before the click.
            end = min(click, ready + 3000)
            sequence = [ready, *(t for t in updates if t < end), end]
            longest = max(b - a for a, b in zip(sequence, sequence[1:]))
            print(f'Score stress, longest redraw interval {longest:.1f} ms, ready to click {click-ready:.1f} ms')
            if args.score == 'early' and click - ready > 1000:
                sys.exit('Animation timers blocked the early click')
            if phases['closed'] - click > 1500:
                sys.exit('Exit animation waited on pending text timers')
            if args.opponents == 7 and longest > 1000:
                sys.exit('Scoreboard did not present the animation while under load')


if __name__ == '__main__':
    options = arguments()
    directory = smoke.prepare_isolated(options.game_dir, 'Benchmark')
    start(options, directory)
    report(options, directory)
