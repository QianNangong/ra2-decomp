# SPDX-License-Identifier: MIT
"""Exercise the import gate with tiny in-memory PE32 fixtures, without running any game."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'modern'))
from verify_pe import verify


def image(*regular, delay=(), old_delay=False, fallback=False, extra=b''):
    """One mapped section with independent import and delay-load descriptors."""
    data = bytearray(0x1200)
    pe = 0x80
    opt = pe + 24
    section = opt + 224
    base = 0x400000
    cursor = 0x400

    def put(at, fields, *values):
        struct.pack_into('<' + fields, data, at, *values)

    def rva(offset):
        return offset - 0x200 + 0x1000

    def add(payload):
        nonlocal cursor
        offset = cursor
        cursor = (offset + len(payload) + 3) & ~3
        assert cursor <= len(data)
        data[offset:offset + len(payload)] = payload
        return rva(offset)

    data[:2] = b'MZ'
    put(0x3c, 'I', pe)
    put(pe, '4sHHIIIHH', b'PE\0\0', 0x14c, 1, 0, 0, 0, 224, 0x102)
    put(opt, 'H', 0x10b)
    put(opt + 28, 'I', base)
    put(opt + 40, 'HH', 6, 1)
    put(opt + 48, 'HH', 6, 1)
    put(opt + 60, 'I', 0x200)
    put(opt + 68, 'H', 2)
    put(opt + 92, 'I', 16)
    put(section, '8sIIII', b'.rdata', 0x1000, 0x1000, 0x1000, 0x200)
    for index, table, stride, imports in ((1, 0x200, 20, regular), (13, 0x300, 32, delay)):
        if not imports:
            continue
        put(opt + 96 + index * 8, 'II', rva(table), stride * (len(imports) + 1))
        bias = base if index == 13 and old_delay else 0
        for dll, *names in imports:
            name = add(dll.encode() + b'\0') + bias
            entries = []
            for symbol in names:
                if isinstance(symbol, int):
                    entries.append(0x80000000 | symbol)
                else:
                    entries.append(add(b'\0\0' + symbol.encode() + b'\0') + bias)
            raw = struct.pack('<' + 'I' * (len(entries) + 1), *entries, 0)
            lookup = add(raw) + bias
            addresses = add(raw) + bias
            if index == 1:
                put(table, '5I', 0 if fallback else lookup, 0, 0, name, addresses)
            else:
                put(table, '8I', int(not old_delay), name, 0, addresses, lookup, 0, 0, 0)
            table += stride
    add(extra)
    return data


D2D = ('D2D1.DLL', 1)


class PlayerImports(unittest.TestCase):
    def test_win7_exports_and_ordinal_fallback(self):
        regular, delayed = verify(image(
            D2D, ('dSoUnD.dLl', 1), ('kernel32.dll', 'GetThreadErrorMode', 'SetThreadErrorMode'),
            ('user32.dll', 'SetProcessDPIAware'), ('wsock32.dll', 1111), fallback=True))
        self.assertEqual(regular['d2d1'], {1})
        self.assertEqual(regular['kernel32'], {'GetThreadErrorMode', 'SetThreadErrorMode'})
        self.assertEqual(delayed, {})

    def test_delay_rva_and_legacy_va(self):
        for old in (False, True):
            with self.subTest(old=old):
                _, delayed = verify(image(('d2d1.dll', 'D2D1CreateFactory'),
                                          delay=[('WINMM.dll', 'timeGetTime'), ('OLEAUT32.dll', 33)],
                                          old_delay=old))
                self.assertEqual(delayed, {'winmm': {'timeGetTime'}, 'oleaut32': {33}})

    def test_dynamic_probes_are_not_static_dependencies(self):
        probes = ('GetSystemTimePreciseAsFileTime\0WaitOnAddress\0GetDpiForWindow\0'
                  'api-ms-win-core-synch-l1-2-0.dll\0blowfish.tlb\0OtherBlowfish.dll\0')
        verify(image(D2D, ('kernel32', 'GetProcAddress', 'LoadLibraryExW'),
                     extra=probes.encode() + probes.encode('utf-16le')))

    def test_reject_new_and_unreviewed_exports(self):
        for dll, symbol in [('kernel32', 'GetSystemTimePreciseAsFileTime'),
                            ('kernel32', 'GetTempPath2W'), ('kernel32', 'WaitOnAddress'),
                            ('kernel32', 'SetThreadInformation'), ('kernel32', 'SomeFutureFunction'),
                            ('user32', 'AdjustWindowRectExForDpi'), ('user32', 'CreateFileA'),
                            ('d2d1', 999), ('dsound', 999), ('oleaut32', 999)]:
            with self.subTest(dll=dll, symbol=symbol):
                with self.assertRaisesRegex(ValueError, f'normal {dll}.*{symbol}'):
                    verify(image(D2D, (dll, symbol)))
                with self.assertRaisesRegex(ValueError, f'delay {dll}.*{symbol}'):
                    verify(image(D2D, delay=[(dll, symbol)], old_delay=True))

    def test_reject_new_contracts_and_runtime_dependencies(self):
        for dll in ('api-ms-win-core-synch-l1-2-0', 'api-ms-win-crt-runtime-l1-1-0',
                    'shcore', 'dcomp', 'vcruntime140', 'ucrtbase', 'ext-ms-win-ntuser-window-l1-1-0'):
            with self.subTest(dll=dll):
                with self.assertRaisesRegex(ValueError, dll):
                    verify(image(D2D, (dll + '.dll', 1)))

    def test_reject_old_archive_reader(self):
        for literal in ('BlOwFiSh.DlL', r'C:\Game\blowfish.dll', 'game/Blowfish.dll'):
            for encoding in ('ascii', 'utf-16le'):
                with self.subTest(literal=literal, encoding=encoding):
                    with self.assertRaisesRegex(ValueError, 'Blowfish.dll'):
                        verify(image(D2D, extra=(literal + '\0').encode(encoding)))
        for delayed in (False, True):
            entry = ('Blowfish.DLL', 'DllGetClassObject')
            with self.assertRaisesRegex(ValueError, 'Blowfish.dll'):
                verify(image(D2D, delay=[entry]) if delayed else image(D2D, entry))

    def test_reject_directdraw_and_smoke_player(self):
        with self.assertRaisesRegex(ValueError, 'Direct2D'):
            verify(image(('kernel32', 'Sleep')))
        with self.assertRaisesRegex(ValueError, 'DirectDraw'):
            verify(image(D2D, delay=[('DDRAW.DLL', 'DirectDrawCreate')]))
        with self.assertRaisesRegex(ValueError, 'test driver'):
            verify(image(D2D, extra=b'TEST WinMain'))

    def test_reject_wrong_target_and_broken_tables(self):
        for offset, value in ((0x84, 0x8664), (0x98, 0x20b), (0x98 + 42, 2), (0x98 + 50, 2),
                              (0x98 + 68, 3), (0x98 + 108, 20), (0x200 + 12, 0x3000)):
            invalid = image(D2D)
            struct.pack_into('<H', invalid, offset, value)
            with self.subTest(offset=offset):
                with self.assertRaises(ValueError):
                    verify(invalid)
        valid = image(D2D)
        for size in (0, 32, 63, 0x80, 0x99, 0x13a, 0x200, 0x11ff):
            with self.subTest(size=size):
                with self.assertRaises(ValueError):
                    verify(valid[:size])


if __name__ == '__main__':
    unittest.main()
