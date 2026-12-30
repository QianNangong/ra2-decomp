# SPDX-License-Identifier: MIT
"""Exercise the actual player binary on a private, never-activated Windows desktop."""
import argparse
import ctypes
import os
from pathlib import Path
import shutil
import subprocess
import time

import win32api
import win32con
import win32event
import win32gui
import win32process

from stage import ROOT, stage
from verify_pe import inspect

OUTPUT = ROOT / 'build/modern/Player'
PLAYER = ROOT / 'build/modern/Release/gamemd-modern.exe'


def prepare(game_dir):
    if OUTPUT.resolve() != OUTPUT or OUTPUT == game_dir.resolve() or OUTPUT in game_dir.resolve().parents:
        raise ValueError('A dedicated local directory is required')
    inspect(PLAYER)
    stage(game_dir, 'Player')
    exe = OUTPUT / PLAYER.name
    config = OUTPUT / 'RA2MD.INI'
    if exe.is_symlink() or config.is_symlink():
        raise ValueError('Expected local test files')
    shutil.copyfile(PLAYER, exe)
    if exe.read_bytes() != PLAYER.read_bytes():
        raise ValueError('Test binary differs from the Release build')
    # The separate movie test already covers first-run playback.
    config.write_bytes(b'[Intro]\r\nPlay=no\r\n[Video]\r\nScreenWidth=1920\r\nScreenHeight=1080\r\n')
    return exe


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


def exercise(user, desktop, child, pid, mode, borderless):
    windows = []

    @ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t)
    def collect(hwnd, _):
        if win32process.GetWindowThreadProcessId(hwnd)[1] == pid and win32gui.GetClassName(hwnd) == "Yuri's Revenge":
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
        gw, gh = (1920, 1080) if game else (800, 600)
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
            if 1314 in controls():
                return
            if win32event.WaitForSingleObject(child, 0) != win32event.WAIT_TIMEOUT:
                raise RuntimeError('Player closed before opening the in-game menu')
            if not controls():
                win32gui.PostMessage(windows[0], win32con.WM_KEYDOWN, win32con.VK_ESCAPE, 0x10001)
                win32gui.PostMessage(windows[0], win32con.WM_KEYUP, win32con.VK_ESCAPE, -1073676287)
        raise TimeoutError(f'Waiting for the pause menu, visible buttons {sorted(controls())}')

    press('main', 1006, 1667, timeout=90)
    if mode == 'load':
        press('single player', 1670, 1673)
        press('load saved game', 1670, 1039)
    else:
        press('single player', 1670, 1401)
        press('skirmish', 1559, 1450)
        press('map list', 1733, 1411)
        press('random map', 1568, 1472)
        press('map list', 1411, 1733)
    if mode == 'save':
        launch = wait_for(1450, 1559, 12)
        dialog = win32gui.GetParent(launch)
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
        time.sleep(2)
        if 1059 in controls():
            press('score', 1059, 1059, True)
    press('skirmish', 1450, 1472, timeout=30)
    press('single player', 1401, 1670)
    press('main', 1667, 1006)
    press('confirm exit', 2, 1454)
    if win32event.WaitForSingleObject(child, 15000) == win32event.WAIT_TIMEOUT:
        raise TimeoutError('The player did not exit through the confirmation dialog')
    code = win32process.GetExitCodeProcess(child)
    if code:
        raise RuntimeError(f'Unexpected exit 0x{code & 0xffffffff:08x}')


def run(exe, borderless, mode):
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
        child, thread, pid, _ = win32process.CreateProcess(
            str(exe), subprocess.list2cmdline([str(exe), *options]), None, None,
            False, 0, None, str(OUTPUT), startup)
        thread.Close()
        try:
            exercise(user, desktop, child, pid, mode, borderless)
        finally:
            if win32event.WaitForSingleObject(child, 0) == win32event.WAIT_TIMEOUT:
                win32process.TerminateProcess(child, 124)
                win32event.WaitForSingleObject(child, 5000)
            child.Close()
    finally:
        user.CloseDesktop(desktop)
    print(f'Release player passed {mode}, return and normal shutdown')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game-dir', type=Path, default=ROOT / 'Command & Conquer Red Alert II')
    parser.add_argument('--borderless', action='store_true')
    parser.add_argument('--save-roundtrip', action='store_true')
    args = parser.parse_args()
    player = prepare(args.game_dir)
    if args.save_roundtrip:
        before = set(OUTPUT.glob('*.sav'))
        run(player, args.borderless, 'save')
        new_files = set(OUTPUT.glob('*.sav')) - before
        if len(new_files) != 1:
            raise RuntimeError(f'Expected one new save, got {new_files}')
        saved = new_files.pop()
        if not saved.stat().st_size:
            raise RuntimeError('Empty saved game')
        print(f'Player saved {saved.name}: {saved.stat().st_size} bytes')
        run(player, args.borderless, 'load')
    else:
        run(player, args.borderless, 'menus')
