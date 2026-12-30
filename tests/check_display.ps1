# SPDX-License-Identifier: GPL-3.0-or-later
# Run in an x86 v145 developer shell after the main project's PrepareHeaders target.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Force -Path build/display | Out-Null
    $sources = @(
        'tests/transfer.cpp', 'src/combuf.cpp', 'src/stimer.cpp', 'src/ra2_i.cpp', 'src/cstream.cpp',
        'src/ini_text.cpp', 'src/trim.cpp', 'src/crc.cpp', 'src/cstraw.cpp',
        'tests/display.cpp', 'src/convert.cpp', 'src/alphalighting.cpp', 'src/_alpha.cpp', 'src/_zbuffer.cpp', 'src/blit.cpp', 'src/stbuffer.cpp', 'src/rle.cpp', 'src/polygon.cpp', 'src/abuffer.cpp', 'src/zbuffer.cpp', 'src/buff.cpp',
        'src/d2d_display.cpp', 'src/dsurface.cpp', 'src/xsurface.cpp', 'src/rgb.cpp', 'src/radbeam_shape.cpp',
        'src/fastmath.cpp', 'src/fastmathtab.cpp', 'src/preview_codec.cpp',
        'src/lzo1x_c.cpp', 'src/lzo1x_d.cpp', 'src/lzopipe.cpp', 'src/lzostraw.cpp',
        'src/pipe.cpp', 'src/straw.cpp', 'src/xpipe.cpp', 'src/xstraw.cpp'
    )
    $options = @(
        '/nologo', '/std:c++17', '/Gr', '/EHsc', '/MT', '/Zc:wchar_t-', '/O1', '/Gy',
        '/DWIN32', '/DNDEBUG', '/DWINVER=0x0601', '/D_WIN32_WINNT=0x0601', '/DRA2_DISPLAY_TESTS',
        '/D_CRT_SECURE_NO_WARNINGS', '/D_CRT_NONSTDC_NO_WARNINGS', '/D_USE_32BIT_TIME_T',
        '/utf-8', '/W2', '/Iinclude', '/Ibuild/modern/include', '/Ibuild/modern/include/vqalib',
        '/Fobuild\display\', '/Febuild\display\display_test.exe'
    )
    & cl.exe @options @sources /link /OPT:REF /MACHINE:X86 '/SUBSYSTEM:CONSOLE,6.01' user32.lib gdi32.lib d2d1.lib ws2_32.lib winmm.lib ole32.lib uuid.lib comsupp.lib
    if ($LASTEXITCODE -ne 0) { throw "Display test build failed ($LASTEXITCODE)" }
    & .\build\display\display_test.exe
    if ($LASTEXITCODE -ne 0) { throw "Display test failed ($LASTEXITCODE)" }
} finally {
    Pop-Location
}
