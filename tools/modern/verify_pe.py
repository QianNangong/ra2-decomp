# SPDX-License-Identifier: MIT
"""Check the Win32 player's PE headers and linked Win7 dependencies without executing it."""
import argparse
from pathlib import Path
import re
import struct


# This is the game's reviewed import surface, not a database of all Windows APIs.
# A toolset can add a new DLL, API-set contract, ordinal, or function that never
# appeared in a list of Win8+ names. Require review of the exact module/export
# pair instead. Check new symbols against the minimum client in the Windows SDK
# docs or a Win7 x86 export table before adding them. Bink is local game media.
# Do not check free-standing GetProcAddress strings: YY-Thunks probes newer APIs.
_EXPORTS = {
    'advapi32': """
        RegCloseKey RegCreateKeyExA RegDeleteKeyA RegDeleteValueA RegEnumKeyExA RegOpenKeyExA
        RegQueryInfoKeyA RegQueryInfoKeyW RegQueryValueExA RegSetValueExA
    """,
    'binkw32': """
        _BinkClose@4 _BinkCopyToBuffer@28 _BinkDoFrame@4 _BinkGetError@0 _BinkGoto@12 _BinkNextFrame@4
        _BinkOpen@8 _BinkOpenDirectSound@4 _BinkPause@8 _BinkSetSoundSystem@8 _BinkSetVolume@8
        _BinkWait@4
    """,
    'comctl32': 'InitCommonControls',
    'd2d1': 'D2D1CreateFactory',
    'dsound': 'DirectSoundCreate',
    'gdi32': """
        CreateDIBSection CreateFontIndirectA CreateSolidBrush DeleteDC DeleteObject GdiFlush GetBkColor
        GetBkMode GetDeviceCaps GetStockObject GetTextColor GetTextMetricsA SelectObject SetBkColor
        SetBkMode SetTextColor TextOutA
    """,
    'imm32': 'ImmAssociateContext ImmGetCompositionStringA ImmGetContext ImmNotifyIME',
    'iphlpapi': 'GetAdaptersInfo',
    'kernel32': """
        AcquireSRWLockExclusive AcquireSRWLockShared AllocConsole AreFileApisANSI ClearCommError
        CloseHandle CompareFileTime CompareStringW CopyFileA CreateDirectoryA CreateEventA
        CreateEventExW CreateEventW CreateFileA CreateFileMappingA CreateFileMappingW CreateFileW
        CreateMutexA CreateMutexW CreateProcessA CreateProcessW CreateRemoteThread CreateThread
        CreateThreadpoolWork CreateWaitableTimerExW DecodePointer DeleteCriticalSection DeleteFileA
        DeleteFileW DosDateTimeToFileTime EncodePointer EnterCriticalSection EscapeCommFunction
        ExitProcess FileTimeToDosDateTime FileTimeToLocalFileTime FileTimeToSystemTime FindClose
        FindFirstFileA FindFirstFileExW FindNextFileA FindNextFileW FindResourceA FlsAlloc FlsFree
        FlsGetValue FlsSetValue FlushFileBuffers FormatMessageA FormatMessageW FreeConsole
        FreeEnvironmentStringsW FreeLibrary GetACP GetCPInfo GetCommMask GetCommModemStatus
        GetCommState GetCommandLineA GetCommandLineW GetConsoleCP GetConsoleMode GetConsoleOutputCP
        GetCurrentDirectoryA GetCurrentProcess GetCurrentProcessId GetCurrentThread GetCurrentThreadId
        GetDateFormatW GetDiskFreeSpaceA GetDllDirectoryW GetDriveTypeA GetEnvironmentStringsW
        GetEnvironmentVariableW GetExitCodeProcess GetExitCodeThread GetFileAttributesA
        GetFileAttributesExW GetFileInformationByHandle GetFileInformationByHandleEx GetFileSize
        GetFileSizeEx GetFileTime GetFileType GetFullPathNameA GetFullPathNameW GetLastError
        GetLogicalDriveStringsA GetLogicalDrives GetModuleFileNameA GetModuleFileNameW GetModuleHandleA
        GetModuleHandleExW GetModuleHandleW GetNativeSystemInfo GetOEMCP GetOverlappedResult
        GetProcAddress GetProcessHeap GetStartupInfoA GetStartupInfoW GetStdHandle GetStringTypeW
        GetSystemDirectoryW GetSystemInfo GetSystemTime GetSystemTimeAsFileTime GetTempFileNameA
        GetTempFileNameW GetTempPathW GetThreadErrorMode GetTickCount GetTickCount64 GetTimeFormatW
        GetTimeZoneInformation GetVersion GetVersionExA GetVersionExW GetVolumeInformationA
        GetWindowsDirectoryA GlobalMemoryStatus HeapAlloc HeapCreate HeapDestroy HeapFree HeapReAlloc
        HeapSize InitializeConditionVariable InitializeCriticalSection
        InitializeCriticalSectionAndSpinCount InitializeCriticalSectionEx InitializeSListHead
        InitializeSRWLock IsBadCodePtr IsBadReadPtr IsDBCSLeadByte IsDebuggerPresent
        IsProcessorFeaturePresent IsValidCodePage LCMapStringW LeaveCriticalSection LoadLibraryA
        LoadLibraryExA LoadLibraryExW LoadLibraryW LoadResource LocalFree LockResource MapViewOfFile
        MapViewOfFileEx MoveFileExA MoveFileExW MulDiv MultiByteToWideChar OpenEventA
        OpenMutexA OpenProcess OutputDebugStringA
        OutputDebugStringW PurgeComm QueryFullProcessImageNameW QueryPerformanceCounter
        QueryPerformanceFrequency RaiseException ReadConsoleInputW ReadConsoleW ReadFile ReleaseMutex
        ReleaseSRWLockExclusive ReleaseSRWLockShared ResetEvent RtlCaptureContext RtlUnwind
        SetCommState SetCommTimeouts SetConsoleMode SetCurrentDirectoryA SetEndOfFile
        SetEnvironmentVariableW SetErrorMode SetEvent SetFileInformationByHandle SetFilePointer
        SetFilePointerEx SetFileTime SetLastError SetStdHandle SetThreadErrorMode SetThreadPriority
        SetUnhandledExceptionFilter SetupComm SizeofResource Sleep SleepConditionVariableCS
        SleepConditionVariableSRW SystemTimeToFileTime TerminateProcess TlsAlloc TlsFree TlsGetValue
        TlsSetValue TryAcquireSRWLockExclusive TryAcquireSRWLockShared TryEnterCriticalSection
        UnhandledExceptionFilter UnmapViewOfFile VerSetConditionMask VerifyVersionInfoW VirtualAlloc
        VirtualAllocEx VirtualFree VirtualFreeEx VirtualProtect VirtualQuery WaitForMultipleObjects
        WaitForSingleObject WaitForSingleObjectEx WakeAllConditionVariable WakeConditionVariable
        WideCharToMultiByte WriteConsoleW WriteFile WriteProcessMemory lstrcatA lstrcmpiA lstrlenA
    """,
    'ole32': """
        CLSIDFromString CoCreateGuid CoCreateInstance CoDisconnectObject CoRegisterClassObject
        CoRevokeClassObject CoTaskMemAlloc CoTaskMemFree CoTaskMemRealloc OleInitialize OleRun
        OleUninitialize
    """,
    'oleaut32': 'RegisterActiveObject RevokeActiveObject SysAllocString VarUI4FromStr',
    'shell32': 'FindExecutableA ShellExecuteA',
    'user32': """
        AdjustWindowRect AdjustWindowRectEx BeginPaint BringWindowToTop CallWindowProcA CharNextA
        CharToOemBuffA CheckDlgButton ChildWindowFromPointEx ClientToScreen CloseWindow
        CreateDialogIndirectParamA CreateDialogParamA CreateWindowExA CreateWindowExW DefWindowProcA
        DestroyWindow DialogBoxIndirectParamA DialogBoxParamA DispatchMessageA EnableWindow EndDialog
        EndPaint EnumChildWindows EnumDisplaySettingsA EnumDisplaySettingsW FindWindowA
        GetAsyncKeyState GetCapture GetClassNameA GetClientRect GetCursorPos GetDC GetDesktopWindow
        GetDlgCtrlID GetDlgItem GetFocus GetForegroundWindow GetKeyNameTextA GetKeyState GetMenu
        GetMonitorInfoA GetMonitorInfoW GetNextDlgTabItem GetParent GetSysColor GetSystemMetrics
        GetTopWindow GetUpdateRect GetWindow GetWindowContextHelpId GetWindowLongA GetWindowRect
        GetWindowThreadProcessId IntersectRect InvalidateRect IsChild IsDialogMessageA
        IsDlgButtonChecked IsIconic IsProcessDPIAware IsRectEmpty IsWindow IsWindowEnabled
        IsWindowVisible KillTimer LoadCursorA LoadIconA LoadImageA LockWindowUpdate LogicalToPhysicalPoint
        MapVirtualKeyA MapWindowPoints MessageBoxA MessageBoxIndirectA MessageBoxW MonitorFromWindow
        MoveWindow MsgWaitForMultipleObjectsEx OffsetRect PeekMessageA PhysicalToLogicalPoint
        PostMessageA PostQuitMessage PtInRect RedrawWindow RegisterClassA RegisterClassW RegisterHotKey
        ReleaseCapture ReleaseDC ScreenToClient SendDlgItemMessageA SendMessageA SetCapture SetCursor
        SetCursorPos SetDlgItemTextA SetFocus SetForegroundWindow SetProcessDPIAware SetRect SetTimer
        SetWindowLongA SetWindowPos ShowCursor ShowWindow SystemParametersInfoA ToAscii
        TranslateAcceleratorA TranslateMessage UnionRect UnregisterClassA UpdateWindow ValidateRect
        WaitForInputIdle WinHelpA WindowFromPoint wsprintfA
    """,
    'version': 'GetFileVersionInfoA GetFileVersionInfoSizeA VerQueryValueA',
    'winmm': 'timeBeginPeriod timeEndPeriod timeGetTime timeKillEvent timeSetEvent',
    'wsock32': """
        EnumProtocolsA WSAAsyncSelect WSACleanup WSAGetLastError WSAStartup bind closesocket
        gethostbyname gethostname getsockopt htonl htons inet_addr inet_ntoa ioctlsocket ntohl ntohs
        recvfrom sendto setsockopt socket
    """,
}
WIN7_IMPORTS = {library: set(names.split()) for library, names in _EXPORTS.items()}
# The x86 SDK links several entry points by ordinal. Keep these distinct from
# named exports so an unknown ordinal is never silently accepted.
WIN7_IMPORTS['comctl32'].add(17)  # InitCommonControls
WIN7_IMPORTS['d2d1'].add(1)       # D2D1CreateFactory
WIN7_IMPORTS['dsound'].add(1)     # DirectSoundCreate
WIN7_IMPORTS['oleaut32'].update({2, 33, 34, 277})
WIN7_IMPORTS['wsock32'].update({
    2, 3, 7, 8, 9, 10, 11, 12, 14, 15, 17, 20, 21, 23, 52, 57, 101, 111, 115, 116, 1111,
})


class PlayerPE:
    """Read just PE32 import metadata. No dependency on dumpbin or Python packages.

    Struct definitions and RVA conventions:
    https://learn.microsoft.com/windows/win32/debug/pe-format
    """

    def __init__(self, data: bytes):
        self.data = data
        if data[:2] != b'MZ':
            raise ValueError('Missing MZ signature')
        pe, = self._read('I', 0x3c)
        signature, machine, count, _, _, _, size, flags = self._read('4sHHIIIHH', pe)
        opt = pe + 24
        if (signature != b'PE\0\0' or machine != 0x14c or self._read('H', opt) != (0x10b,)
                or not flags & 2 or flags & 0x2000):
            raise ValueError('Expected a Win32 x86 executable')
        if size < 96 or not 1 <= count <= 96:
            raise ValueError('Invalid PE32 optional header or section count')
        os_version = self._read('HH', opt + 40)
        gui_version = self._read('HH', opt + 48)
        if self._read('H', opt + 68) != (2,) or gui_version != (6, 1) or os_version > (6, 1):
            raise ValueError(f'Expected Windows GUI 6.01, got OS {os_version}, subsystem {gui_version}')
        self.base, = self._read('I', opt + 28)
        headers, = self._read('I', opt + 60)
        directories, = self._read('I', opt + 92)
        if directories > (size - 96) // 8 or not opt + size + 40 * count <= headers <= len(data):
            raise ValueError('Invalid PE32 directory count or truncated section table')
        self.directories = [self._read('II', opt + 96 + i * 8) for i in range(directories)]
        # RVAs may also point into the mapped headers. Never walk out of a
        # section into unrelated raw bytes or past a truncated import table.
        self.regions = [(0, headers, 0)]
        for i in range(count):
            virtual, va, raw_size, raw = self._read('IIII', opt + size + 40 * i + 8)
            if not raw_size:
                continue
            if raw < headers or raw + raw_size > len(data):
                raise ValueError('Truncated or invalid PE section')
            self.regions.append((va, min(virtual or raw_size, raw_size), raw))

    def _read(self, fmt, at):
        try:
            return struct.unpack_from('<' + fmt, self.data, at)
        except struct.error as error:
            raise ValueError(f'Truncated PE structure at file offset 0x{at:x}') from error

    def _range(self, rva, size):
        for va, length, raw in self.regions:
            if va <= rva and rva + size <= va + length:
                return raw + rva - va, raw + length
        raise ValueError(f'Invalid or unbacked import RVA 0x{rva:x}')

    def _string(self, rva, hint=0):
        start, limit = self._range(rva, hint + 1)
        start += hint
        end = self.data.find(b'\0', start, limit)
        if end <= start:
            raise ValueError(f'Invalid import name at RVA 0x{rva:x}')
        return self.data[start:end].decode('ascii')

    def _symbols(self, lookup, address_base):
        pos, limit = self._range(lookup, 4)
        while pos + 4 <= limit:
            value, = self._read('I', pos)
            if not value:
                return
            if value & 0x80000000:
                if value & 0x7fff0000:
                    raise ValueError('Invalid ordinal in PE32 import lookup table')
                yield value & 0xffff
            else:
                yield self._string(value - address_base, hint=2)
            pos += 4
        raise ValueError('Unterminated import lookup table')

    def imports(self, delayed=False):
        index, stride = (13, 32) if delayed else (1, 20)
        results = {}
        if index >= len(self.directories):
            return results
        rva, size = self.directories[index]
        if not rva and not size:
            return results
        if not rva or size < stride:
            raise ValueError('Incomplete import directory')
        pos, _ = self._range(rva, size)
        for offset in range(pos, pos + size - stride + 1, stride):
            values = self._read('8I' if delayed else '5I', offset)
            if not any(values):
                return results
            if delayed:
                attributes, name, _, address, lookup, _, _, _ = values
                # Older delay-load descriptors use VAs, modern ones use RVAs.
                if attributes not in (0, 1):
                    raise ValueError(f'Unknown delay-load attributes 0x{attributes:x}')
                address_base = 0 if attributes == 1 else self.base
            else:
                lookup, _, _, name, address = values
                lookup = lookup or address
                address_base = 0
            if not name or not address or not lookup:
                raise ValueError('Incomplete import descriptor')
            library = self._string(name - address_base).lower().removesuffix('.dll')
            symbols = set(self._symbols(lookup - address_base, address_base))
            if not symbols:
                raise ValueError(f'Empty import lookup table for {library}')
            self._range(address - address_base, 4)
            results.setdefault(library, set()).update(symbols)
        raise ValueError('Unterminated import descriptor table')

    def check_literals(self):
        # Legacy startup loaded Blowfish.dll explicitly, so the normal import
        # directory alone cannot catch its return. Match only the DLL literal
        # or a path ending in it, not class names, TLBs or unrelated strings.
        for _, length, raw in self.regions[1:]:
            section = self.data[raw:raw + length]
            if b'TEST WinMain' in section:
                raise ValueError('The player executable contains the test driver')
            if (re.search(rb'(?:^|[\x00\\/])blowfish\.dll\x00', section, re.IGNORECASE)
                    or re.search(rb'(?:^|[\x00\\/]\x00)' + re.escape('blowfish.dll\0'.encode('utf-16le')),
                                 section, re.IGNORECASE)):
                raise ValueError('Found legacy Blowfish.dll loader name in the player')


def verify(data: bytes):
    player = PlayerPE(data)
    regular = player.imports()
    delayed = player.imports(delayed=True)
    unknown = []
    for label, libraries in (('normal', regular), ('delay', delayed)):
        for dll, symbols in sorted(libraries.items()):
            if dll == 'blowfish':
                raise ValueError(f'Unexpected {label} dependency on Blowfish.dll')
            if dll == 'ddraw':
                raise ValueError(f'Unexpected {label} DirectDraw dependency')
            if dll not in WIN7_IMPORTS:
                unknown.append(f'{label} {dll}.dll')
                continue
            for entry in sorted(symbols - WIN7_IMPORTS[dll], key=str):
                symbol = f'#{entry}' if isinstance(entry, int) else entry
                unknown.append(f'{label} {dll}.dll!{symbol}')
    if unknown:
        raise ValueError('Unreviewed Windows 7 imports: ' + ', '.join(unknown))
    if not {1, 'D2D1CreateFactory'}.intersection(regular.get('d2d1', set())):
        raise ValueError('Expected a Direct2D factory import')
    player.check_literals()
    return regular, delayed


def inspect(path: Path):
    try:
        regular, delayed = verify(path.read_bytes())
    except (OSError, ValueError) as error:
        raise SystemExit(f'{path.name}: {error}') from error
    count = sum(len(symbols) for symbols in regular.values())
    late = sum(len(symbols) for symbols in delayed.values())
    dlls = ', '.join(sorted(regular.keys() | delayed.keys()))
    print(f'{path.name} is x86, Windows GUI 6.01, Direct2D. Win7 import check passed '
          f'({count} normal, {late} delay, no Blowfish.dll). Imported DLLs: {dlls}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('player', type=Path)
    inspect(parser.parse_args().player)
