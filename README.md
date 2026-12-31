# ra2-decomp · Yuri’s Revenge for modern Windows

[中文构建与运行指南](MODERN.md) · [Gameplay fixes](PORT-FIXES.md) · [Contributing](CONTRIBUTING.md)

This fork builds a native Win32 version of *Command & Conquer: Red Alert 2 – Yuri’s Revenge* from the [community reconstruction of version 1.001](https://github.com/gibbo101/ra2-decomp/tree/0a083716e9b68eeb72e203baa6ed2f28aae4c87f). The goal is to preserve the feel of the original game while modernizing the engine, fixing gameplay bugs and making changes testable. The upstream project documents how it reproduced the retail executable. This fork measures behaviour in the running game. Both projects have used AI assistance.

**You need your own installation of Yuri’s Revenge.** The repository contains source and tools. It does not supply retail maps, artwork, movies, audio or game binaries.

## Download and play

Download the [latest Win32 ZIP](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip) and [SHA-256 checksum](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip.sha256). Extract the ZIP to a new writable folder. Follow [PLAY.txt](tools/modern/PLAY.txt) to copy the required files from your installation, then run `gamemd-modern.exe`. Add `-win` for windowed mode. Keep your original saves separate.

[Release Win32](https://github.com/QianNangong/ra2-decomp/actions/workflows/release.yml) builds each commit introduced by a push to `main`. Each passing commit gets its own [release](https://github.com/QianNangong/ra2-decomp/releases) tagged `build-<12-character SHA>`. The ZIP includes the source revision in `PLAY.txt` so LAN players can check their builds.

## Build from source

Install a stable Visual Studio 2026 or Build Tools release with Desktop development with C++, MSVC v145 x86/x64, the matching ATL component, Windows SDK and NuGet. Install Git and Python 3.11 or newer. From PowerShell in the repository root, run

```powershell
.\build.ps1 -GameDir 'D:\SteamLibrary\steamapps\common\Command & Conquer Red Alert II'
.\build\modern\Release\gamemd-modern.exe -win
```

Omit `-GameDir` if the game is in `Command & Conquer Red Alert II` inside the checkout. The script reads your installation and stages a playable copy under `build/modern/Release`. It leaves existing settings and saved games there in place. Run `.\build.ps1 -BuildOnly` for a source build without staging data. After the initial setup you can open [ra2-decomp.sln](ra2-decomp.sln) and select `Release | Win32` or `Debug | Win32`.

The script chooses the newest installed stable 14.5x toolset. The first build fetches missing headers from a [pinned OpenTS TibSun revision](https://github.com/OpenTS-Developers/TibSun/tree/dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4) and restores [YY-Thunks via NuGet](https://www.nuget.org/packages/YY-Thunks/1.2.3). The game targets Windows 7 (PE32 subsystem 6.01) and uses the static C++ runtime. Import checks run after the build. Native Windows 7 play testing remains outstanding.

## What changes for players

- The front end stays at 800×600. Choose the game resolution in `RA2MD.INI` or pass a switch such as `-1920x1080`. Both windowed and borderless modes use proportional nearest-neighbour scaling. Switching away from a single-player game opens its pause menu.
- C++ draws the terrain, units and effects in 32-bit colour. Direct2D 1.0 presents the finished frame. Original indexed assets and faction colours still work.
- The default build starts directly. Local files and mounted MIX archives take priority over fallback media. Use `-CD "E:\Disc Files"` for a separate media directory. MIX support is built in and does not require COM registration of Blowfish.dll.
- **Original saves and incompatible development saves cannot be loaded.** The game keeps its existing save locations and menus. New saves use versioned fields and object IDs.
- LAN games use IPv4 UDP. All players need matching builds, game data and maps. See [LAN configuration](PORT-FIXES-LAN.md).

## Verification and references

Run `.\build.ps1 -Tests` with the game installed. For the full suite, install `pywin32` and run

```powershell
python -m pip install pywin32
.\build.ps1 -Tests -PlayerTests -GameTests -Movies -LanTests
```

The suite exercises the Release player, a move to a second monitor when available, instrumented game sessions, menu frames, movies, save and load across processes, recovery from damaged saves and two LAN peers on loopback. Tests stage their own data under `build/modern`. Keep personal saves outside the test directories.

| Area | Guide |
| --- | --- |
| Original gameplay and selected Antares and Phobos fixes | [Gameplay](PORT-FIXES.md) |
| Direct2D, controls, maps and video | [Display and input](PORT-FIXES-UI.md) |
| Movement, locomotion and aircraft | [Movement](PORT-FIXES-MOVEMENT.md) |
| Save format, mission state and recovery | [Save and load](PORT-FIXES-SAVE.md) |
| Multiplayer and local peer tests | [LAN](PORT-FIXES-LAN.md) |

ra2-decomp is an independent community project. Electronic Arts has no affiliation with this project and does not endorse it. *Command & Conquer*, *Red Alert* and *Yuri’s Revenge* are trademarks of Electronic Arts Inc.

## Origins

The VC6-era tools and progress reports describe the [upstream 1.001 baseline](https://github.com/gibbo101/ra2-decomp/tree/0a083716e9b68eeb72e203baa6ed2f28aae4c87f). The current engine is validated with the checks above.

The original reconstruction followed [Byte Tactics](https://github.com/HectorBailey/byte-tactics),
the matching decompilation of *Total Annihilation*. A checker compiled each function with
the original compiler and compared its bytes as agents worked through each module. Yuri's Revenge descends from *Tiberian Sun*, so thousands of
functions started from [OpenTS](https://github.com/OpenTS-Developers)'s
[TibSun archive](https://github.com/OpenTS-Developers/TibSun) and Electronic Arts'
GPL-released Westwood source. The other Red Alert 2 decompilations supplied matched twins,
names and the whole-executable link. [Plan](docs/PLAN.md) and the [rounds](docs/rounds/)
record how it was done.

## License and acknowledgements

- **Game source** (`src/`, `include/`) is licensed under GNU GPL version 3 or later. See [COPYING.md](COPYING.md). Part
  of it derives from source Electronic Arts released under the GPL (Command & Conquer,
  Red Alert, Renegade, Generals) and from [OpenTS](https://github.com/OpenTS-Developers), so
  Electronic Arts' additional terms at the end of `COPYING.md` apply to that material.
- **Tooling and data** use the MIT licence in `LICENSE` unless marked otherwise. The engine tests carry the licence indicated in each source file.
  `tools/permute.py` and `tools/permute_mutate.py` are adapted from the MIT-licensed
  tools of [Byte Tactics](https://github.com/HectorBailey/byte-tactics) and keep their
  notice.

Neither licence grants any right to Electronic Arts' trademarks or to the game itself.

The original notices are retained in the C++ ports. The second copyright line and the last line
appear only when the file carries Electronic Arts or OpenTS material.

```cpp
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 ra2-decomp contributors
// Copyright 2025 Electronic Arts Inc.; 2026 OpenTS contributors
// Derived from Electronic Arts source code; EA's GPL Section 7 terms apply (COPYING.md).
```

[ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md) thanks the contributors and the projects whose
work made ra2-decomp possible.
