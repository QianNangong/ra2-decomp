# SPDX-License-Identifier: GPL-3.0-or-later
# Select the latest installed stable VS 2026 toolset, including Build Tools.
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$GameDir = (Join-Path $PSScriptRoot 'Command & Conquer Red Alert II'),
    [string]$Python = 'python',
    [switch]$BuildOnly,
    [switch]$RequireCD,
    [switch]$RequireLauncher,
    [switch]$Tests,
    [switch]$GameTests,
    [switch]$LanTests,
    [switch]$PlayerTests,
    [switch]$Movies
)
$ErrorActionPreference = 'Stop'
if ($Movies) { $GameTests = $true }
if (($GameTests -or $LanTests -or $PlayerTests) -and ($BuildOnly -or $RequireCD -or $RequireLauncher)) {
    throw 'Game tests require a staged game and the default direct-launch build.'
}
if ($PlayerTests -and $Configuration -ne 'Release') {
    throw 'Player tests exercise the Release executable. Use -PlayerTests with the default configuration.'
}
if ($Tests -and ($BuildOnly -or $Configuration -ne 'Release')) {
    throw 'The engine tests link the staged Release objects. Use -Tests with the default configuration.'
}

function Invoke-PortPython {
    & $Python @args
    if ($LASTEXITCODE -ne 0) { throw "Python step failed ($LASTEXITCODE) $args" }
}

function Invoke-GameBuild([string]$Config, [switch]$Smoke, [switch]$Lan) {
    $options = @(
        'ra2-decomp.sln', '/restore', '/nologo', '/m', '/v:minimal',
        '/p:Platform=Win32', "/p:Configuration=$Config",
        "/p:RA2GameDir=$GameDir", "/p:PythonExe=$Python",
        "/p:RA2RequireCD=$([int]$RequireCD.IsPresent)",
        "/p:RA2RequireLauncher=$([int]$RequireLauncher.IsPresent)"
    )
    if ($Smoke -or $Lan) { $options += '/p:RA2GameTests=true' }
    if ($Lan) { $options += '/p:RA2LanTests=true' }
    & $msbuild @options
    if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
    if ($Lan) { return } # lan_game_test.py stages a separate copy for each peer.
    $output = if ($Smoke) { 'Smoke' } else { $Config }
    if (!$BuildOnly) {
        Invoke-PortPython tools/modern/stage.py --configuration $output --game-dir $GameDir
    }
    if (!$Smoke) { Invoke-PortPython tools/modern/verify_pe.py "build/modern/$output/gamemd-modern.exe" }
}

$GameDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($GameDir)
if (!$BuildOnly -and !(Test-Path -LiteralPath (Join-Path $GameDir 'gamemd.exe'))) {
    throw 'Missing gamemd.exe. Specify your game installation with -GameDir or use -BuildOnly.'
}
$where = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $where)) { throw 'Install Visual Studio with MSVC v145 (x86/x64), ATL v145, and the Windows SDK.' }
$installs = & $where -products '*' -version '[18.0,19.0)' -property installationPath
$candidates = foreach ($path in $installs) {
    # The stable product's default file excludes side-by-side preview compilers.
    $default = Join-Path $path 'VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt'
    if (!(Test-Path -LiteralPath $default)) { continue }
    $number = (Get-Content -LiteralPath $default -Raw).Trim()
    if ($number -notmatch '^14\.5[0-9]\.\d+$') { continue }
    $tool = Join-Path $path "VC\Tools\MSVC\$number"
    if (!(Test-Path -LiteralPath (Join-Path $tool 'bin\Hostx64\x86\cl.exe'))) { continue }
    if (!(Test-Path -LiteralPath (Join-Path $tool 'atlmfc\include\atlbase.h'))) { continue }
    $exe = Join-Path $path 'MSBuild\Current\Bin\amd64\MSBuild.exe'
    if (Test-Path -LiteralPath $exe) {
        [PSCustomObject]@{ Path = $path; MSBuild = $exe; Version = [version]$number }
    }
}
$chosen = $candidates | Sort-Object Version -Descending | Select-Object -First 1
if (!$chosen) { throw 'Install a stable VS 2026 release with the latest MSVC 14.5x x86 tools, ATL, Windows SDK and NuGet.' }
$msbuild = $chosen.MSBuild
$version = $chosen.Version.ToString(2)
Push-Location -LiteralPath $PSScriptRoot
try {
    Import-Module (Join-Path $chosen.Path 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $chosen.Path -SkipAutomaticLocation -DevCmdArguments "-arch=x86 -host_arch=x64 -vcvars_ver=$version -no_logo"
    if ($env:VCToolsVersion -ne $chosen.Version.ToString() -or $env:VSCMD_ARG_TGT_ARCH -ne 'x86') {
        throw "Could not select the x86 v145 compiler ($version)."
    }
    Invoke-PortPython tools/modern/prepare.py --fetch --game-dir $GameDir
    Invoke-GameBuild $Configuration
    if ($Tests) {
        Invoke-PortPython -B tests/test_verify_pe.py
        & .\tests\check_portable_kernels.ps1
        & .\tests\check_display.ps1
        Invoke-PortPython tests/check_map_previews.py $GameDir
        Invoke-PortPython tools/modern/save_test.py --engine
        Invoke-PortPython tools/modern/lan_test.py
    }
    if ($PlayerTests) {
        Invoke-PortPython tools/modern/player_test.py --game-dir $GameDir --save-roundtrip
        Invoke-PortPython tools/modern/player_test.py --game-dir $GameDir --borderless
    }
    if ($GameTests) {
        Invoke-GameBuild 'Release' -Smoke
        Invoke-PortPython tools/modern/smoke.py --mode menus --skirmish --resolution 1920x1080 --evidence skirmish --timeout 180
        Invoke-PortPython tools/modern/smoke.py --mode menus --resolution 640x480 --evidence campaign --timeout 180
        Invoke-PortPython tools/modern/smoke.py --mode delete --game-dir $GameDir --resolution 1920x1080 --evidence single --timeout 180
        Invoke-PortPython tools/modern/smoke.py --mode delete --game-dir $GameDir --resolution 3440x1440 --extended --evidence ultrawide --timeout 180
        Invoke-PortPython tools/modern/smoke.py --mode random --borderless --extended --resolution 1366x768 --evidence random --timeout 240
        Invoke-PortPython tools/modern/smoke.py --mode focus --resolution 1024x768 --evidence window --timeout 120
        Invoke-PortPython tools/modern/smoke.py --mode focus --borderless --resolution 1920x1080 --evidence borderless --timeout 120
        Invoke-PortPython tools/modern/smoke.py --mode suite --extended --resolution 800x600 --evidence allied --timeout 240
        Invoke-PortPython tools/modern/smoke.py --mode suite --soviet --borderless --extended --resolution 1366x768 --evidence soviet --timeout 240
        Invoke-PortPython tools/modern/smoke.py --mode suite --skirmish --extended --resolution 1920x1080 --evidence versus --timeout 240
        if ($Movies) { Invoke-PortPython tools/modern/smoke.py --mode movies --borderless --evidence movies --timeout 600 }
    }
    if ($LanTests) {
        Invoke-GameBuild 'Release' -Lan
        Invoke-PortPython tools/modern/lan_game_test.py --game-dir $GameDir
    }
} finally {
    Pop-Location
}
