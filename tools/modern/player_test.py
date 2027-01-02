# SPDX-License-Identifier: MIT
"""Exercise the actual player binary on a private, never-activated Windows desktop."""
import argparse
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

import commctrl
import win32api
import win32con
import win32event
import win32gui
import win32process

from stage import ROOT, stage
from import_artwork import ResourceReader, group_id
from verify_pe import inspect

OUTPUT = ROOT / 'build/modern/Player'
PLAYER = ROOT / 'build/modern/Release/gamemd-modern.exe'


def prepare(game_dir, ra2_only):
    if OUTPUT.resolve() != OUTPUT or OUTPUT == game_dir.resolve() or OUTPUT in game_dir.resolve().parents:
        raise ValueError('A dedicated local directory is required')
    inspect(PLAYER)
    stage(game_dir, OUTPUT.name, ra2_only=ra2_only)
    exe = OUTPUT / PLAYER.name
    if exe.is_symlink():
        raise ValueError('Expected a local test executable')
    shutil.copyfile(PLAYER, exe)
    if exe.read_bytes() != PLAYER.read_bytes():
        raise ValueError('Test binary differs from the Release build')
    for edition in (['RA2'] if ra2_only else ['RA2', 'YR']):
        configure(edition)
    return exe


def configure(edition, video='ScreenWidth=1920\r\nScreenHeight=1080\r\n'):
    config = OUTPUT / ('RA2.INI' if edition == 'RA2' else 'RA2MD.INI')
    if config.is_symlink():
        raise ValueError('Expected a local configuration file')
    # The separate movie test already covers first-run playback.
    config.write_bytes(('[Intro]\r\nPlay=no\r\n[Video]\r\n' + video).encode('ascii'))


def check_identity(user, exe, window, edition):
    expected = 'Red Alert 2' if edition == 'RA2' else "Yuri's Revenge"
    if win32gui.GetClassName(window) != expected or win32gui.GetWindowText(window) != expected:
        raise RuntimeError(f'Incorrect class/title, expected {expected}')

    # Compare both icon images Windows receives, not process-local handles.
    ptr, word = ctypes.c_void_p, ctypes.c_int
    user.LoadImageW.argtypes = [ptr, ptr, word, word, word, word]
    user.LoadImageW.restype = ptr
    user.DestroyIcon.argtypes = [ptr]
    gdi = ctypes.WinDLL('gdi32', use_last_error=True)
    gdi.GetBitmapBits.argtypes = [ptr, word, ptr]

    def bitmap(handle):
        if not handle:
            return b''
        handle = int(handle)
        size = gdi.GetBitmapBits(handle, 0, None)
        data = ctypes.create_string_buffer(size)
        if not size or gdi.GetBitmapBits(handle, size, data) != size:
            raise RuntimeError('Cannot read icon bitmap')
        return data.raw

    def image(handle):
        if not handle:
            raise RuntimeError('Missing window icon')
        _, _, _, mask, color = win32gui.GetIconInfo(handle)
        try:
            return bitmap(mask), bitmap(color)
        finally:
            for h in (mask, color):
                if h:
                    win32gui.DeleteObject(h)

    with ResourceReader(exe) as reader:
        for which, width, height in ((1, 11, 12), (0, 49, 50)):
            actual = win32gui.SendMessage(window, win32con.WM_GETICON, which, 0)
            ref = user.LoadImageW(reader.module, group_id(93, edition == 'YR'), win32con.IMAGE_ICON,
                                  user.GetSystemMetrics(width), user.GetSystemMetrics(height), 0)
            try:
                if image(actual) != image(ref):
                    raise RuntimeError(f'Unexpected {expected} window icon ({which})')
            finally:
                if ref:
                    user.DestroyIcon(ref)
    print(f'{exe.name} title, window class and both {expected} icons passed', flush=True)


def monitor(window):
    return win32api.GetMonitorInfo(win32api.MonitorFromWindow(window, win32con.MONITOR_DEFAULTTONEAREST))['Monitor']


def move_player(window):
    # This is the test player's real HWND on its private desktop. Exercise a
    # second monitor without moving the user's pointer or changing display modes.
    source = monitor(window)
    left, top, right, bottom = win32gui.GetWindowRect(window)
    w, h = right - left, bottom - top
    for handle, _, _ in win32api.EnumDisplayMonitors():
        info = win32api.GetMonitorInfo(handle)
        if info['Monitor'] == source:
            continue
        x0, y0, x1, y1 = info['Work']
        if x1 - x0 < w or y1 - y0 < h:
            continue
        x, y = x0 + (x1 - x0 - w) // 2, y0 + (y1 - y0 - h) // 2
        flags = win32con.SWP_NOSIZE | win32con.SWP_NOACTIVATE | win32con.SWP_NOZORDER | win32con.SWP_ASYNCWINDOWPOS
        win32gui.SetWindowPos(window, 0, x, y, 0, 0, flags)
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            if monitor(window) == info['Monitor']:
                print(f"Player moved from {source} to {info['Monitor']}", flush=True)
                return info['Monitor']
            time.sleep(0.03)
        raise RuntimeError('Window remained on its first monitor')
    print('Second-monitor test skipped. No other monitor fits the menu window.')
    return None


def exercise(user, desktop, child, pid, mode, borderless, exe, edition, shell):
    windows = []

    @ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t)
    def collect(hwnd, _):
        if win32process.GetWindowThreadProcessId(hwnd)[1] == pid and win32gui.GetClassName(hwnd) in ("Yuri's Revenge", "Red Alert 2"):
            windows.append(hwnd)
        return 1

    def controls():
        result = {}

        def add(hwnd, _):
            if (win32gui.IsWindowVisible(hwnd) and win32gui.IsWindowEnabled(hwnd) and
                    win32gui.GetClassName(hwnd).lower() == 'button'):
                result[win32gui.GetDlgCtrlID(hwnd)] = hwnd
            return True

        if not windows:
            user.EnumDesktopWindows(ctypes.c_void_p(desktop), collect, 0)
        if windows:
            win32gui.EnumChildWindows(windows[0], add, None)
        return result

    def wait_for(marker, action, timeout):
        end = time.monotonic() + timeout
        observed = {}
        while time.monotonic() < end:
            if win32event.WaitForSingleObject(child, 0) != win32event.WAIT_TIMEOUT:
                raise RuntimeError(f'Game closed before button {action}')
            try:
                observed = controls()
                if marker in observed and action in observed:
                    return observed[action]
            except win32gui.error:
                pass  # A dialog may disappear in the middle of enumeration.
            time.sleep(0.03)
        raise TimeoutError(f'Waiting for {marker}/{action}, visible buttons {sorted(observed)}')

    def click(button, game=False):
        main = windows[0]
        if win32process.GetWindowThreadProcessId(main)[1] != pid or not win32gui.IsChild(main, button):
            raise RuntimeError('Lost the test window')
        left, top, right, bottom = win32gui.GetWindowRect(button)
        x, y = win32gui.ScreenToClient(main, ((left + right) // 2, (top + bottom) // 2))
        _, _, width, height = win32gui.GetClientRect(main)
        gw, gh = (1920, 1080) if game else shell
        if not (0 <= x < gw and 0 <= y < gh and width and height):
            raise ValueError(f'Unexpected menu geometry {x}, {y} in {width}x{height}')
        w, h = min(width, height * gw // gh), min(height, width * gh // gw)
        x = (width - w) // 2 + (2 * x + 1) * w // (2 * gw)
        y = (height - h) // 2 + (2 * y + 1) * h // (2 * gh)
        pos = (y << 16) | x
        win32gui.PostMessage(main, win32con.WM_LBUTTONDOWN, win32con.MK_LBUTTON, pos)
        win32gui.PostMessage(main, win32con.WM_LBUTTONUP, 0, pos)

    # A second button distinguishes dialogs sharing the same Back/Cancel id.
    start = time.monotonic()
    moved_to = None

    def press(name, marker, action, game=False, timeout=12):
        nonlocal start, moved_to
        wait_for(marker, action, timeout)
        elapsed = time.monotonic() - start
        time.sleep(0.65)  # The original 18-cel slide takes 540 ms.
        button = wait_for(marker, action, 3)
        if action == 1667 or name == 'identity':
            check_identity(user, exe, windows[0], edition)
        if not borderless and action == 1667:
            moved_to = move_player(windows[0])
        if moved_to and monitor(windows[0]) != moved_to:
            raise RuntimeError(f'Player jumped back to a different monitor at {name}')
        print(f'Player {name} controls visible after {elapsed:.2f}s, button {action}', flush=True)
        start = time.monotonic()
        click(button, game)

    def pause():
        deadline = time.monotonic() + 60
        while time.monotonic() < deadline:
            time.sleep(2)
            visible = controls()
            if 1314 in visible:
                return
            if 1745 in visible:
                raise RuntimeError('The skirmish reached the results screen before the save/load test could pause')
            if win32event.WaitForSingleObject(child, 0) != win32event.WAIT_TIMEOUT:
                raise RuntimeError('Player closed before opening the in-game menu')
            if not visible:
                win32gui.PostMessage(windows[0], win32con.WM_KEYDOWN, win32con.VK_ESCAPE, 0x10001)
                win32gui.PostMessage(windows[0], win32con.WM_KEYUP, win32con.VK_ESCAPE, -1073676287)
        raise TimeoutError(f'Waiting for the pause menu, visible buttons {sorted(controls())}')

    if mode == 'identity':
        press('identity', 1667, 1006, timeout=90)
    else:
        press('main', 1006, 1667, timeout=90)
    if mode == 'load':
        press('single player', 1670, 1673)
        press('load saved game', 1670, 1039)
    elif mode != 'identity':
        press('single player', 1670, 1401)
        press('skirmish', 1559, 1450)
        press('map list', 1733, 1411)
        press('random map', 1568, 1472)
        press('map list', 1411, 1733)
    if mode == 'save':
        launch = wait_for(1450, 1559, 12)
        dialog = win32gui.GetParent(launch)
        # The save/load test waits for the real Esc menu. At speed 6 an
        # unattended MCV can lose the match between polls. Select speed 4
        # in this test lobby only. The performance suite exercises speed 6.
        speed = win32gui.GetDlgItem(dialog, 1321)
        win32gui.SendMessage(speed, commctrl.TBM_SETPOS, True, 4)
        if win32gui.SendMessage(speed, commctrl.TBM_GETPOS, 0, 0) != 4:
            raise RuntimeError('Could not set the save/load test game speed')
        combo = win32gui.GetDlgItem(dialog, 1291)
        if win32gui.SendMessage(combo, win32con.CB_SETCURSEL, 2, 0) != 2:
            raise RuntimeError('Could not select the computer opponent')
        win32gui.SendMessage(dialog, win32con.WM_COMMAND, (win32con.CBN_SELCHANGE << 16) | 1291, combo)
        press('start skirmish', 1450, 1559)
    if mode in ('load', 'save'):
        pause()
        if mode == 'save':
            press('pause menu', 1314, 1311, True)
            press('save to new slot', 1670, 1735, True)
            press('save notice', 1454, 1454, True, 45)
        press('pause menu', 1670, 1314, True)
        press('leave match', 1670, 1737, True)
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            visible = controls()
            if 1450 in visible and 1472 in visible:
                break
            # Skirmish uses the multiplayer results template. The campaign
            # continue button has a different ID in both editions.
            score = next((key for key in (1745, 1059) if key in visible), None)
            if score is not None:
                press('score', score, score, True)
                break
            time.sleep(0.05)
    if mode != 'identity':
        press('skirmish', 1450, 1472, timeout=30)
        press('single player', 1401, 1670)
        press('main', 1667, 1006)
    press('confirm exit', 2, 1454)
    if win32event.WaitForSingleObject(child, 15000) == win32event.WAIT_TIMEOUT:
        raise TimeoutError('The player did not exit through the confirmation dialog')
    code = win32process.GetExitCodeProcess(child)
    if code:
        raise RuntimeError(f'Unexpected exit 0x{code & 0xffffffff:08x}')


def missing_data(user, desktop, child, pid, edition):
    """No game archives are installed. Retry once, then cancel the same mode."""
    expected = 'Red Alert 2' if edition == 'RA2' else "Yuri's Revenge"
    archive = 'LANGUAGE.MIX' if edition == 'RA2' else 'LANGMD.MIX'
    dialogs = []

    @ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t)
    def find(hwnd, _):
        if (win32process.GetWindowThreadProcessId(hwnd)[1] == pid and
                win32gui.GetClassName(hwnd) == '#32770' and win32gui.IsWindowVisible(hwnd)):
            dialogs.append(hwnd)
        return 1

    def has_filename(hwnd, texts):
        if win32gui.GetClassName(hwnd).lower() == 'static':
            buf = ctypes.create_unicode_buffer(512)
            user.SendMessageW(ctypes.c_void_p(hwnd), win32con.WM_GETTEXT, len(buf), buf)
            texts.append(buf.value)
        return True

    last = None
    for response in (win32con.IDRETRY, win32con.IDCANCEL):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            if win32event.WaitForSingleObject(child, 0) != win32event.WAIT_TIMEOUT:
                raise RuntimeError(f'{edition} closed without reporting missing data')
            dialogs.clear()
            user.EnumDesktopWindows(ctypes.c_void_p(desktop), find, 0)
            if dialogs and dialogs[0] != last:
                dialog = dialogs[0]
                texts = []
                win32gui.EnumChildWindows(dialog, has_filename, texts)
                title = win32gui.GetWindowText(dialog)
                if title != expected or not any(archive in msg.upper() for msg in texts):
                    raise RuntimeError(f'Unexpected data prompt for {edition}: {title}, {texts}')
                if not win32gui.GetDlgItem(dialog, response):
                    raise RuntimeError('Missing Retry or Cancel control')
                last = dialog
                win32gui.PostMessage(dialog, win32con.WM_COMMAND, response, 0)
                break
            time.sleep(0.05)
        else:
            raise RuntimeError(f'No prompt for missing {archive}')
    if (win32event.WaitForSingleObject(child, 10000) != win32event.WAIT_OBJECT_0 or
            win32process.GetExitCodeProcess(child) != 1):
        raise RuntimeError('Cancelling the resource prompt did not stop startup')


def run(exe, borderless, mode, edition, flags=None, shell=None):
    user = ctypes.WinDLL('user32', use_last_error=True)
    user.CreateDesktopW.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_void_p,
                                    ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p]
    user.CreateDesktopW.restype = ctypes.c_void_p
    user.CloseDesktop.argtypes = [ctypes.c_void_p]
    startup = win32process.STARTUPINFO()
    startup.lpDesktop = f'RA2PlayerTest-{os.getpid()}'
    desktop = user.CreateDesktopW(startup.lpDesktop, None, None, 0, 0x01ff, None)
    if not desktop:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        options = [] if borderless else ['-win']
        options.extend(['-' + edition] if flags is None else flags)
        if not shell:
            shell = (1920, 1080) if edition == 'RA2' else (800, 600)
        print(f'Checking {exe.name} {" ".join(options)} for {edition}, menu {shell}', flush=True)
        child, thread, pid, _ = win32process.CreateProcess(
            str(exe), subprocess.list2cmdline([str(exe), *options]), None, None,
            False, 0, None, str(exe.parent), startup)
        thread.Close()
        try:
            if mode == 'missing':
                missing_data(user, desktop, child, pid, edition)
            else:
                exercise(user, desktop, child, pid, mode, borderless, exe, edition, shell)
        finally:
            if win32event.WaitForSingleObject(child, 0) == win32event.WAIT_TIMEOUT:
                win32process.TerminateProcess(child, 124)
                win32event.WaitForSingleObject(child, 5000)
            child.Close()
    finally:
        user.CloseDesktop(desktop)
    print(f'Release player passed {mode} and shutdown checks')


def identities(player):
    with tempfile.TemporaryDirectory(dir=OUTPUT, prefix='missing-') as tmp:
        empty = Path(tmp)
        for item in (player, OUTPUT / 'binkw32.dll'):
            shutil.copy2(item, empty / item.name)
        for edition in ('RA2', 'YR'):
            run(empty / player.name, False, 'missing', edition)
    run(player, False, 'identity', 'YR', [])
    run(player, False, 'identity', 'RA2', ['-rA2', '-YR', '-1280x720'], (1280, 720))
    for alias in ('GaMe.exe', 'RA2.EXE'):
        copy = OUTPUT / alias
        # Never replace an existing executable, including a real installation.
        with copy.open('xb') as file:
            file.write(player.read_bytes())
        try:
            configure('RA2', '')
            run(copy, False, 'identity', 'RA2', [], (640, 480))
            run(copy, False, 'identity', 'YR', ['-yR', '-RA2'])
        finally:
            copy.unlink()
    configure('RA2', 'ScreenWidth=1024\r\nScreenHeight=768\r\nAllowModeToggle=yes\r\n')
    run(player, False, 'identity', 'RA2', ['-ra2'], (640, 400))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', type=Path, default=ROOT / 'Command & Conquer Red Alert II')
    parser.add_argument('--borderless', action='store_true')
    parser.add_argument('--save-roundtrip', action='store_true')
    parser.add_argument('--edition', choices=('YR', 'RA2'), default='YR')
    parser.add_argument('--ra2-only', action='store_true')
    parser.add_argument('--identities', action='store_true')
    parser.add_argument('--player', type=Path, default=PLAYER)
    args = parser.parse_args()
    PLAYER = args.player.resolve()
    if args.ra2_only:
        if args.identities or args.edition != 'RA2':
            parser.error('--ra2-only requires --edition RA2 and cannot test YR identities')
        OUTPUT = OUTPUT.with_name('PlayerRA2')
    player = prepare(args.game_dir, args.ra2_only)
    if args.identities:
        identities(player)
    elif args.save_roundtrip:
        saves = OUTPUT / 'Saves' / args.edition
        before = set(saves.glob('*.sav'))
        run(player, args.borderless, 'save', args.edition)
        new_files = set(saves.glob('*.sav')) - before
        if len(new_files) != 1:
            raise RuntimeError(f'Expected one new save, got {new_files}')
        saved = new_files.pop()
        if not saved.stat().st_size:
            raise RuntimeError('Empty saved game')
        print(f'Player saved {saved.name}: {saved.stat().st_size} bytes')
        run(player, args.borderless, 'load', args.edition)
    else:
        run(player, args.borderless, 'menus', args.edition)
