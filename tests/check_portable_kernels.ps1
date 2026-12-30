# SPDX-License-Identifier: GPL-3.0-or-later
# Run in an x86 v145 developer shell after the main project's PrepareHeaders target.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Force -Path build/kernels | Out-Null
    $sources = @(
        'tests/portable_kernels.cpp', 'src/lcw.cpp', 'src/audiocodec.cpp',
        'src/vqalib/unvqframes.cpp', 'src/cliprect.cpp', 'src/fastmathtab.cpp',
        'src/getcpu.cpp', 'src/mpu.cpp'
    )
    $options = @(
        '/nologo', '/std:c++17', '/Gr', '/EHsc', '/MT', '/Zc:wchar_t-', '/O1', '/Gy',
        '/DWIN32', '/DNDEBUG', '/DWINVER=0x0601', '/D_WIN32_WINNT=0x0601',
        '/D_CRT_SECURE_NO_WARNINGS', '/D_CRT_NONSTDC_NO_WARNINGS', '/D_USE_32BIT_TIME_T',
        '/utf-8', '/W2', '/Iinclude', '/Ibuild/modern/include', '/Ibuild/modern/include/vqalib',
        '/Fobuild\kernels\', '/Febuild\kernels\portable_kernels.exe'
    )
    & cl.exe @options @sources /link /OPT:REF /MACHINE:X86 '/SUBSYSTEM:CONSOLE,6.01'
    if ($LASTEXITCODE -ne 0) { throw "Kernel test build failed ($LASTEXITCODE)" }
    & .\build\kernels\portable_kernels.exe
    if ($LASTEXITCODE -ne 0) { throw "Kernel test failed ($LASTEXITCODE)" }

    $sources = @(
        'tests/blowfish_compat.cpp', 'src/blowfish.cpp', 'src/blowpipe.cpp',
        'src/blwstraw.cpp', 'src/straw.cpp', 'src/pipe.cpp'
    )
    $options[-1] = '/Febuild\kernels\blowfish_compat.exe'
    & cl.exe @options @sources /link /OPT:REF /MACHINE:X86 '/SUBSYSTEM:CONSOLE,6.01'
    if ($LASTEXITCODE -ne 0) { throw "Blowfish test build failed ($LASTEXITCODE)" }
    & .\build\kernels\blowfish_compat.exe
    if ($LASTEXITCODE -ne 0) { throw "Blowfish compatibility test failed ($LASTEXITCODE)" }
} finally {
    Pop-Location
}
