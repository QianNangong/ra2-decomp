# ra2-decomp · Red Alert 2 and Yuri’s Revenge for modern Windows

[中文构建与运行指南](MODERN.md) · [RA2 1.006 behaviour](PORT-RA2-GAMEPLAY.md) · [Gameplay fixes](PORT-FIXES.md) · [Contributing](CONTRIBUTING.md)

This fork brings **Red Alert 2 1.006** and **Yuri’s Revenge 1.001** to one Win32 executable. It aims to preserve each game’s rules, campaigns and interface while modernizing the engine and fixing bugs. This includes intentional 32-bit overflow used by some custom crate bonuses. The two source reconstructions are [Red Alert 2 1.006](https://github.com/RobinDigitalPro/ra2-1006-decomp/tree/f978f4eff2bba0fdb1ca53b79eedcae26879ee19) and [Yuri’s Revenge 1.001](https://github.com/gibbo101/ra2-decomp/tree/0a083716e9b68eeb72e203baa6ed2f28aae4c87f). This fork checks the running game. The upstream projects document how they reproduced the original executables. AI assistance has been used in this work.

**Bring your own game files.** RA2 works with a base-game installation. YR also needs the expansion. Commercial maps, artwork, movies, audio and original executables are not included.

## Download and play

Choose a release marked **RA2 + YR**. Download the [latest Win32 ZIP](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip) and its [SHA-256 checksum](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip.sha256). Extract to a new writable folder and follow [PLAY.txt](tools/modern/PLAY.txt) to copy your game data. Start the game from that folder.

| Game | Windowed launch | Configuration | Saves and progress |
| --- | --- | --- | --- |
| Red Alert 2 | `.\gamemd-modern.exe -RA2 -win` | `RA2.INI` and `KEYBOARD.INI` | `Saves\RA2` |
| Yuri’s Revenge | `.\gamemd-modern.exe -YR -win` | `RA2MD.INI` and `KEYBOARDMD.INI` | `Saves\YR` |

The first `-RA2` or `-YR` argument wins, ignoring case. With neither argument, a file named `ra2.exe` or `game.exe` selects RA2. All other names, including `gamemd-modern.exe`, select YR. Keep the original executable names in the original installation. The selected game stays fixed until exit, including when data is missing.

The main menu shows `1.006 RE` for RA2 or `1.001 RE` for YR. Both modes share one Windows product, **Red Alert 2 & Yuri's Revenge**. Its numeric file and product versions come from the commit count of the current checkout.

The EXE uses a [three-faction icon](src/resources/factions.ico). The window and taskbar show the selected game’s icon. The public ZIP includes a separate set of window icons and cursors for each game. To use your original artwork, run the following optional command in the unpacked folder on Windows with Python 3.11 or later.

```powershell
python .\import_artwork.py --game-dir 'D:\SteamLibrary\steamapps\common\Command & Conquer Red Alert II'
.\gamemd-modern-local.exe -RA2 -win
```

The importer reads the window icons and cursors from your `game.exe` and/or `gamemd.exe` and creates a new copy. It keeps the three-faction file icon and refuses to overwrite existing files. Both mode switches work on the new copy.

[Release Win32](https://github.com/QianNangong/ra2-decomp/actions/workflows/release.yml) builds each commit introduced by a push to `main`. Each passing commit gets its own [release](https://github.com/QianNangong/ra2-decomp/releases) tagged `build-<12-character SHA>`. The ZIP includes the source revision in `PLAY.txt` so LAN players can check their builds.

## Build from source

Install a stable Visual Studio 2026 or Build Tools release with Desktop development with C++, MSVC v145 x86/x64, the matching ATL component, Windows SDK and NuGet. Install Git and Python 3.11 or newer. From PowerShell in the repository root, run

```powershell
.\build.ps1 -GameDir 'D:\SteamLibrary\steamapps\common\Command & Conquer Red Alert II'
.\build\modern\Release\gamemd-modern.exe -win
```

Omit `-GameDir` if the game is in `Command & Conquer Red Alert II` inside the checkout. The script reads your installation and stages a playable copy under `build/modern/Release`. It leaves existing settings and saved games there in place. Run `.\build.ps1 -BuildOnly` for a source build without staging data. After the initial setup you can open [ra2-decomp.sln](ra2-decomp.sln) and select `Release | Win32` or `Debug | Win32`.

The script chooses the newest installed stable 14.5x toolset. The first build fetches missing headers and GUID definitions from a [pinned OpenTS TibSun revision](https://github.com/OpenTS-Developers/TibSun/tree/dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4) and restores [YY-Thunks via NuGet](https://www.nuget.org/packages/YY-Thunks/1.2.3). The game targets Windows 7 (PE32 subsystem 6.01) and uses the static C++ runtime. Import checks run after the build. Neither the private reference tree nor the original executables are required for a clean `-BuildOnly` build. Native Windows 7 play testing remains outstanding.

## What changes for players

- RA2 uses the configured resolution for its menus, defaults to 640×480 and centers its 640- or 800-pixel layout. `AllowModeToggle=yes` in the `[Video]` section requests a 640×400 menu with a 640×480 fallback. YR keeps its 800×600 front end. A resolution argument such as `-1920x1080` overrides the game dimensions in the selected INI. Both windowed and borderless modes use proportional nearest-neighbour scaling. Switching away pauses a campaign or skirmish until you return. A network match keeps running, even if one player minimizes the window. Losing focus does not send an Esc command.
- The title movie plays continuously as you switch between the main menu, Single Player and Movies & Credits. Losing focus pauses Bink playback until the game is active again.
- C++ draws the terrain, units and effects in 32-bit colour using the original indexed assets, faction colours and depth rules. Direct2D 1.0 keeps the previous frame and uploads changed regions together. At native size, scrolling shifts the texture origin for the battlefield and leaves the controls in place. Scaled windows copy the overlap on the GPU. At native size and integer zoom, targets that retain their contents can redraw just the affected areas. Fractional scaling draws the retained bitmap in one pass to keep nearest-neighbour sampling consistent. The scoreboard batches text updates and leaves unused player slots idle.
- The default build starts directly. Local files and mounted MIX archives take priority over fallback media. Use `-CD "E:\Disc Files"` for a separate media directory. MIX support is built in and does not require COM registration of Blowfish.dll.
- **Previous saves are incompatible.** Files in the game root stay untouched. Each game writes versioned fields, object IDs and a game identifier. Even when copied across directories, the other game’s saves are rejected.
- LAN games use IPv4 UDP. The two games discover separate lobbies. Players must use the same game, compatible builds, game data and maps. See [LAN configuration](PORT-FIXES-LAN.md).

## Verification and references

Run `.\build.ps1 -Tests` with the game installed. For the full suite, install `pywin32` and run

```powershell
python -m pip install pywin32
.\build.ps1 -Tests -PlayerTests -GameTests -CampaignTests -EnduranceTests -Movies -LanTests
```

The suite exercises the Release player, a move to a second monitor when available, instrumented game sessions, menu frames, movies, save and load across processes, recovery from damaged saves and two LAN peers on loopback. The game tests also run a 3840×2160 skirmish in each installed edition. They check all four sidebar tabs, camera motion, the command bar and an early exit from the scoreboard. Campaign checks trigger victories to test transitions, reload each mission’s autosave and compare the replay with an uninterrupted run. Endurance tests sample AI production in 7,200-frame matches and compare restored state with uninterrupted play. The Release save/load check selects speed 4 in its test lobby to leave time to open the pause menu. Tests stage their own data under `build/modern`. Keep personal saves outside the test directories.

To record a hitch in a player build, launch with `-PERFLOG`, for example `.\gamemd-modern.exe -RA2 -PERFLOG`. The game timestamps each session in UTC and appends a summary per second of active play and details for frames lasting at least 100 ms to `RA2-frames.log` or `YR-frames.log` in the working directory. The summary also reports the longest interval between game submissions. Focus transitions and message changes have separate entries. The trace includes the frame after a message change, when the new pixels appear. It records no message text. When reporting a stall, include the map name and nearby `focus`, `message`, `slow`, `gap` or `ending` lines. The `score` line records entry time, the longest gap between message pumps and exit time, including the original transitions. Omit the flag for normal play.

After `.\build.ps1 -GameTests`, run the optional [skirmish benchmark](tools/modern/benchmark.py) on Windows with the same game data and pywin32.

```powershell
python -B tools/modern/benchmark.py --edition RA2 --scenario deploy --hover --resolution 800x600 --frames 7200
python -B tools/modern/benchmark.py --edition RA2 --scenario deploy --hover --resolution 1920x1080 --frames 7200
python -B tools/modern/benchmark.py --edition RA2 --scenario contact --order 7200 --target 79 112 --units 10 --hover --frames 10600 --score late --trace
python -B tools/modern/benchmark.py --edition YR --scenario deploy --map XDEATH.MAP --opponents 7 --pan --hover --frames 13800
python -B tools/modern/benchmark.py --edition RA2 --scenario deploy --resolution 3840x2160 --borderless --pan --shake --toolbar --hover --verify --score early --frames 840 --opponents 7 --map MP22S8.MAP --seed 42
python -B tools/modern/benchmark.py --edition YR --scenario deploy --resolution 3840x2160 --borderless --pan --shake --toolbar --hover --verify --score early --frames 840 --opponents 7 --map XDEATH.MAP
python -B tools/modern/benchmark.py --edition RA2 --scenario deploy --map MP22S8.MAP --opponents 7 --score early --score-stress --frames 740 --trace
python -B tools/modern/benchmark.py --edition RA2 --scenario deploy --pan --hover --shake --toolbar --offscreen-adapter 0 --verify
```

The test uses a private desktop and defaults to speed 6, seed 1006 and a hard Soviet opponent. The contact example sends the US MCV from the right-hand spawn on `MP02T2.MAP` towards the trees below the central cliff. Check the tank sighting and first hit in the log. With `--opponents 7`, six more hard AIs join as random countries. Use a map with eight starts. Add `--game-dir` for a custom installation. Each run keeps its CSV files and captures in a new directory under `build/modern/Benchmark`. Compare the same map, commands, frame count and starting positions. The tool reports game frames per second and Direct2D presentations separately. A private desktop may be occluded. These rates describe game and submission throughput. Visible frame rates also depend on the compositor and monitor. Use `--shake` for repeatable screen shake and `--toolbar` to collapse, reopen and hover over the command bar. At 3840×2160 the US sidebar has 76 cells per tab, one more than the maximum number of buildable items. `--verify` checks the cell count, position and ownership on each tab. It also checks that the source bar stays visible and that its pixels return to the correct position after shaking. It also forces window repaints between game frames and checks that the retained image is presented once without uploading pixels again. Use `--detail` for sprite and voxel timings or `--verify` for pixel comparisons. Omit these diagnostics and `--trace` when measuring throughput.

Use `--score early` to click Continue during the animation or `--score late` to wait. Add `--score-stress` to simulate a slow machine by delaying each text paint by 1 ms during the first three seconds after the table opens. The test measures gaps between redraws and checks that the UI can still process the click and finish the exit animation. The player build has no artificial delays.

To compare GPUs, repeat the same test with `--offscreen-adapter 0`, `--offscreen-adapter 1` and so on. Check the adapter names in the output. The test build draws to a native-size Direct2D surface on the selected DXGI adapter, limits queued frames and skips window scaling and desktop composition. Unavailable adapters fail the test. With `--verify`, the test also reads the surface back and compares RGB values against the CPU picture. Only the test executable links to Direct3D 11 and DXGI for this check. The `TEST perf scroll` line counts camera movement after clamping to the map, changes to the texture origin at native size and copies between bitmaps when scaling. The camera can reach the map edge, especially on large displays. Check these counts before interpreting a scrolling result.

| Area | Guide |
| --- | --- |
| Red Alert 2 1.006 rules, AI, combat and triggers | [Edition differences](PORT-RA2-GAMEPLAY.md) |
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
