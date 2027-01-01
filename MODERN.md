# 构建与运行

同一个 `gamemd-modern.exe` 可以运行《红色警戒 2》1.006（RA2）和《尤里的复仇》1.001（YR）。两版共用现代 Win32 引擎，分别选择规则、任务、界面和资源。程序从自己的源码运行，不调用原版游戏程序。目标是保留两版各自的玩法和操作体验，并修复影响正常游戏的问题。

[1.006 参考工程](https://github.com/RobinDigitalPro/ra2-1006-decomp/tree/f978f4eff2bba0fdb1ca53b79eedcae26879ee19)和 [1.001 原项目](https://github.com/gibbo101/ra2-decomp/tree/0a083716e9b68eeb72e203baa6ed2f28aae4c87f)记录了二进制复原工作。本分支的差异和验证方法见[原版玩法对照](PORT-RA2-GAMEPLAY.md)和[修复说明](PORT-FIXES.md)。

## 下载运行

1. 选择标题含 **RA2 + YR** 的版本，下载[最新 Win32 压缩包](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip)和[对应的 SHA-256 校验文件](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip.sha256)。在下载目录运行下方命令，核对输出与校验文件首列是否相同。
2. 将 ZIP 解压到一个新的可写目录。按包内 [PLAY.txt](tools/modern/PLAY.txt) 从自有游戏目录复制 `BINKW32.dll`、`RA2.TLB`、MIX、地图和语言文件。请保留原安装和存档。
3. 运行 `gamemd-modern.exe -RA2` 或 `gamemd-modern.exe -YR`，窗口模式加 `-win`。只有基础版文件时，请显式选择 `-RA2`。联机时可对照 `PLAY.txt` 末尾的源码提交号确认版本一致。

```powershell
(Get-FileHash -Algorithm SHA256 .\ra2-decomp-win32.zip).Hash
```

[Release Win32](https://github.com/QianNangong/ra2-decomp/actions/workflows/release.yml) 在每次推送到 `main` 时，逐个编译本次新增的提交。每个通过构建、PE 导入、对话框与图标、运算内核、Blowfish 兼容性、显示和双版存档测试的提交都有一份[正式发布](https://github.com/QianNangong/ra2-decomp/releases)，标签为 `build-提交号前12位`。各提交独立执行，只有发布时仍位于 `main` 顶端的提交会标为 Latest。重跑会跳过已发布的版本。需要原版资源的游戏内测试在本地执行。

## 选择游戏

在解压目录下用 PowerShell 运行，或者把参数写到快捷方式的“目标”末尾。

| 命令 | 结果 |
| --- | --- |
| `.\gamemd-modern.exe -RA2 -win` | 窗口模式启动红色警戒 2 |
| `.\gamemd-modern.exe -YR -1920x1080` | 启动尤里的复仇，对局尺寸为 1920×1080 |
| `.\gamemd-modern.exe -ra2 -YR` | 第一个模式参数生效，进入红色警戒 2 |
| `.\gamemd-modern.exe` | 默认进入尤里的复仇 |

模式参数和程序名都不区分大小写。未传模式参数时，只有实际文件名为 `ra2.exe` 或 `game.exe` 才会进入 RA2，其余文件名均进入 YR。显式参数优先于程序名。请使用快捷方式或在独立目录中改名，保留原安装。进程启动后不会切换版本。RA2 可只安装基础版，YR 还需要资料片文件。缺少所选版本的必要数据时按提示重试或取消。

| 数据 | RA2 | YR |
| --- | --- | --- |
| 游戏配置 | `RA2.INI` | `RA2MD.INI` |
| 按键设置 | `KEYBOARD.INI` | `KEYBOARDMD.INI` |
| 语言和核心资源 | `language.mix`、`ra2.mix` | 基础版和 `langmd.mix`、`ra2md.mix` |
| 规则与战役 | `RULES.INI`、`BATTLE.INI`、`MISSION.INI` | `RULESMD.INI`、`BATTLEMD.INI`、`MISSIONMD.INI` |
| 进度与存档 | `Saves\RA2` | `Saves\YR` |

配置文件均在程序目录。规则和战役通常位于 MIX 中，无需单独解包。基础版不加载资料片专用资源包、战役或地图。自制地图使用当前游戏支持的格式和地形。YR 可使用部分基础版地图。

### 版本号

主菜单右下角显示本地化的版本文字，RA2 为 `1.006 RE`，YR 为 `1.001 RE`。后缀只用于界面。两版共用 Windows 文件描述和产品名中的 `Red Alert 2 & Yuri's Revenge`。

[版本生成脚本](tools/modern/build_version.py)使用 `git rev-list --count HEAD` 的结果生成一致的 Windows 文件和产品版本。主版本固定为 1，提交数从最右一段开始，每 65536 次向左进一位。例如 65535 对应 `1.0.0.65535`，65536 对应 `1.0.1.0`。构建不改变 Git 历史，重复构建和未提交的修改不增加编号。协议版本和存档格式仍独立校验。

发布工作流检出完整历史，对每个待发布提交单独计数。源码压缩包、浅克隆或无法读取 Git 历史的本地构建会提示并使用 `1.0.0.0`。已知计数时可设置 `RA2CommitCount` 环境变量或 MSBuild 同名属性。

### 图标和对话框

资源管理器中的 EXE 使用[三阵营图标](src/resources/factions.ico)。窗口标题、窗口类、窗口和任务栏图标以及光标随游戏模式切换。公开包为两版分别提供替代图标和光标。在 Windows 上使用 Python 3.11 或更新版本，可以从自己的安装目录导入原图。

```powershell
python .\import_artwork.py --game-dir 'D:\SteamLibrary\steamapps\common\Command & Conquer Red Alert II'
.\gamemd-modern-local.exe -RA2 -win
```

工具只把 `game.exe` 和 `gamemd.exe` 当作资源文件读取。只有其中一份时只导入该版。默认生成同目录的 `gamemd-modern-local.exe`，可用 `--exe` 指定输入程序、`--out` 指定新文件名。已有文件不会被覆盖。副本保留三阵营文件图标和两种游戏模式。

图标组 91 用于 EXE 文件，92 和 93 分别用于 YR 和 RA2 窗口。构建直接读取仓库中的 ICO。只有修改造型时才需要 Blender 5.2。在仓库根目录运行[建模脚本](tools/artwork/render_factions.py)即可重新渲染。

```powershell
blender --background --factory-startup --python-exit-code 1 --python tools/artwork/render_factions.py
```

脚本在 `build/modern/emblem` 下生成可编辑的 `factions.blend`、透明 PNG 和包含 16 到 256 像素共 11 个尺寸的 `factions.ico`。小尺寸会简化羽片并加粗边线。确认预览后，将 ICO 复制到 `src/resources/factions.ico` 再构建。

[资源表](src/resources/modern.rc)按类型和编号区分资源。RA2 有 97 个对话框，YR 有 98 个。重叠的 96 个编号中，38 个模板完全相同并共享，58 个不同的模板保留 RA2 原编号，把对应 YR 模板移到原编号加 10000。只有查找模板时换算编号，窗口消息、布局和对话框中的控件 ID 保持原值。

## 从源码构建

安装 Visual Studio 2026 或 Build Tools 2026 正式版，选择 C++ 桌面开发、MSVC v145 x86/x64、对应的 ATL、Windows SDK 和 NuGet。还需要 Git 和 Python 3.11 或更高版本。构建机与运行游戏的最低系统要求不同。

在仓库根目录打开 PowerShell，运行

```powershell
.\build.ps1
.\build\modern\Release\gamemd-modern.exe -RA2 -win
```

默认从仓库下的 `Command & Conquer Red Alert II` 读取玩家已有的游戏。其他位置可传入完整目录，例如

```powershell
.\build.ps1 -GameDir 'D:\SteamLibrary\steamapps\common\Command & Conquer Red Alert II'
```

首次运行从 GitHub 获取固定版本的 [OpenTS TibSun](https://github.com/OpenTS-Developers/TibSun/tree/dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4)，并通过 NuGet 还原 [YY-Thunks 1.2.3](https://www.nuget.org/packages/YY-Thunks/1.2.3)。脚本默认把依赖放入 `build/modern/deps/tibsun`，也可复用已有的同版本 `reference/tibsun`。离线构建需事先准备该依赖与 NuGet 包。工程优先使用 `include`，从 TibSun 补齐缺少的头文件和 WOL 标识符定义，并在本地生成 Bink 导入库。若有玩家自己的原版程序，构建时按版本导入图标和光标。公开构建使用 `-BuildOnly`，不需要原版程序、游戏数据或 `reference` 目录。

构建脚本只读取安装目录，复制运行需要的资源与原版运行库到独立的输出目录。不会拷贝旧存档、启动器或第三方图形包装 DLL。输出目录原有的配置文件保留，新增或更新的同名资源可能被重新复制。自行修改资源前请留好副本。仅更新程序时可用 `-BuildOnly`。

| 用途 | 命令 |
| --- | --- |
| 生成并准备正式版 | `.\build.ps1` |
| 只编译链接 | `.\build.ps1 -BuildOnly` |
| 生成无优化调试版 | `.\build.ps1 -Configuration Debug` |
| 选择特定 Python | `.\build.ps1 -Python 'C:\Python313\python.exe'` |
| 检查两个原有开关开启时能否编译 | `.\build.ps1 -Configuration Debug -BuildOnly -RequireCD -RequireLauncher` |

也可打开 [ra2-decomp.sln](ra2-decomp.sln)，选择 `Release | Win32`。首次建议通过脚本准备头文件和资源。IDE 中重新生成会调用 [prepare.py](tools/modern/prepare.py)，游戏目录与 Python 可通过 MSBuild 属性 `RA2GameDir` 和 `PythonExe` 指定。IDE 仅编译和链接，复制资源仍通过脚本进行。

[build.ps1](build.ps1) 在本机 VS2026 正式版中选取版本最高且安装了 x86 和 ATL 的默认 MSVC 14.5x 工具集。升级正式版工具集后重新运行脚本即可。此次验证使用 14.52.37025。工程和 [runtime_options.h](include/runtime_options.h) 校验编译器系列和目标架构。两种配置均启用 C++17、静态运行库、调试符号。Debug 关闭优化并保留 `NDEBUG`。

[工程文件](gamemd.vcxproj) 通过原生 `PackageReference` 引入 YY-Thunks，并指定 `WindowsTargetPlatformMinVersion=6.1.7600.0`。构建时要求 NuGet 选择 `YY_Thunks_for_Win7.obj`。程序内置读取 MIX 所需的 Blowfish 实现，无需安装、复制或注册 `Blowfish.dll`。播放原版 Bink 影片仍需要玩家安装目录中的 `BINKW32.dll`。

## 启动和显示

- 默认直接启动并跳过对局中的启动器复查。编译开关 `RA2_REQUIRE_LAUNCHER` 和 `RA2_REQUIRE_CD` 默认为 0，分别由 `-RequireLauncher` 和 `-RequireCD` 设为 1。对应的 MSBuild 属性是 `RA2RequireLauncher` 和 `RA2RequireCD`。开关改变的是启动检查。文件读取仍支持光驱。
- 本地散装文件优先，其次是已打开的 MIX。读取必需资源时，如果还缺文件，会尝试指定路径、光驱根目录和 `MIXFILES`。可用 `-CD "E:\Disc Files"` 指定备用路径。必需文件找不到时提供重试和取消，可选资源缺失时不会弹出重试框。
- `-win` 或当前版配置文件中 `[Video]` 下的 `Windowed=yes` 使用窗口模式。省略 `-win` 且设置为 `Windowed=no` 时使用无边框全屏。窗口按所在显示器工作区适配，支持跨屏拖动。两种模式都保留桌面分辨率。
- 两版均优先使用 `-1920x1080` 等有效命令行尺寸，其次使用 `[Video]` 的 `ScreenWidth` 和 `ScreenHeight`。对局最小 640×480，单边最大 4096。
- RA2 默认 640×480，菜单画布随配置变化。小尺寸采用 640 布局，至少 800×600 时使用居中的 800×600 面板。`AllowModeToggle=yes` 时菜单优先使用 640×400，失败时回退到 640×480。YR 菜单始终按 800×600 布局。对局内 Esc 菜单使用对局画布。离开对局时先切回菜单画布，再重新布置资源。
- 彩色表面和混色按 32 位像素处理，原资源仍可用索引、调色板和阵营换色。深度、亮度和遮罩有各自的数据格式。C++ 绘制游戏内容，Direct2D 1.0 负责最终显示、等比最近邻缩放与黑边。点击位置按相同的显示区域反向换算。
- 战役和遭遇战失焦时停止推进，切回自动恢复。联机对局在失焦或最小化时继续运行。失焦不会自动打开 Esc 菜单，已经打开的菜单会保留。主菜单和全屏 Bink 影片会在失焦时暂停、切回时续播。具体修复见 [显示、界面与地图](PORT-FIXES-UI.md)。

## 存档和联机

手动档、战役自动档、`SAVEGAME.NET`、`coopsave.ini`、随机地图种子、生成文件和预览缓存都在当前版的 `Saves\RA2` 或 `Saves\YR` 内。手动档仍用 `.SAV`，存读和删除沿用各自菜单。程序不列出、不搬移也不覆盖游戏根目录里的旧档。**原版及先前测试版存档均不兼容**。两版文件头包含各自的模式标识，把存档移入另一版目录也不能读取。

新文件按字段序列化，使用对象 ID 恢复引用。列表先检查文件头，载入时校验正文。保存先写临时文件，成功后替换目标。读档中途失败时尝试用内存快照恢复对局。格式版本由 [save::Version](include/savearchive.h) 定义。

局域网使用 IPv4 UDP，只在相同游戏模式和兼容协议之间发现房间、握手与对战。双方应使用同一构建和相同资源。原版及此前发布的程序无法混联。联机存档事件使用各自的 `SAVEGAME.NET`，保留现有的多人界面。测试使用事件和读档接口验证同步，没有增加联机续局按钮。详见[存档格式和恢复](PORT-FIXES-SAVE.md)和[局域网设置](PORT-FIXES-LAN.md)。

## 验证

运行游戏集成测试需要 Python 的 `pywin32`。在仓库根目录执行

```powershell
python -m pip install pywin32
.\build.ps1 -Tests -PlayerTests -GameTests -CampaignTests -EnduranceTests -Movies -LanTests
```

| 参数 | 验证内容 |
| --- | --- |
| `-Tests` | PE 导入检查、C++ 运算与解码、内置 Blowfish 兼容性、Direct2D、像素运算、资源预览、存档字段、对象引用和本机 UDP 传输 |
| `-PlayerTests` | 对照正式 Release 的程序字节，检查改名、参数优先级、缺资源重试和取消、窗口标题和大小图标。用独立副本经过菜单、选图、遭遇战、实际存档、退出重开、从列表载入及无边框菜单。若有足够大的第二块显示器，窗口版会在此屏继续测试 |
| `-GameTests` | 独立桌面记录菜单提交帧、转场、滑块、选图和随机地图。覆盖 Esc、焦点、单档和双档删除、战役双方与遭遇战、跨进程读档续跑、失败保存和故障回滚 |
| `-CampaignTests` | 包含 `-GameTests`，按战役顺序加载任务，逐关重读自动档并对比第 60 帧，检查训练营衔接、计分页和跨进程续关。胜利由测试程序触发 |
| `-EnduranceTests` | 包含 `-GameTests`，指定盟军、苏军及资料片尤里电脑对手，检查采矿、建造、生产频率和中途存读档 |
| `-Movies` | 包含 `-GameTests` 并完整播放开场标志和首次运行影片，检查解码后第一帧 |
| `-LanTests` | 两个进程通过回环联机。测试大厅建房、退房重进、换国家与地图、重新接受和开局，再单独测试存档、部署和重启读档至第 150 帧。加 `-CampaignTests` 会测试合作战役 |

存在 `ra2md.mix` 时测试两版，否则只运行 RA2 的实机用例。正式版验证使用 `build/modern/Player` 和仅含基础版数据的 `build/modern/PlayerRA2`。带测试入口的程序与正式版分开编译。游戏日志、菜单计时与截图在 `build/modern/Smoke/evidence` 下按场景保存，截图来自成功提交的逻辑画布。删除存档测试每次新建私有目录，只删除测试自己创建的新档，另存截图至 `build/modern/Delete/evidence`。联机测试在 `build/modern/Lan/host` 和 `guest` 运行。请勿在以上目录存放个人存档。开发时可在已构建的对应目录上单独复测

```powershell
python tools/modern/smoke.py --edition RA2 --mode menus --skirmish --resolution 1920x1080 --evidence skirmish
python tools/modern/smoke.py --edition RA2 --mode menus --skirmish --mode-toggle --resolution 1024x768 --evidence small
python tools/modern/smoke.py --edition RA2 --mode delete --soviet --resolution 800x600 --evidence red-dawn --timeout 180
python tools/modern/smoke.py --mode random --extended --borderless --resolution 1366x768 --evidence random
python tools/modern/smoke.py --mode delete --resolution 3440x1440 --extended --evidence ultrawide --timeout 180
python tools/modern/smoke.py --edition YR --mode suite --extended --timeout 240
python tools/modern/smoke.py --edition RA2 --mode progression --soviet --reload-autosaves --timeout 600
python tools/modern/smoke.py --edition YR --mode endurance --opponent YuriCountry --timeout 1200
python tools/modern/smoke.py --edition RA2 --mode roundtrip --bridge --resolution 800x600
python tools/modern/smoke.py --edition RA2 --mode endurance --opponent Russians --seed 193962187 --timeout 1200
python tools/modern/smoke.py --edition RA2 --mode endurance --opponent Russians --seed 221859375 --timeout 1200
python tools/modern/lan_game_test.py --edition BOTH --lobby
python tools/modern/lan_game_test.py --edition BOTH --coop
python tools/modern/verify_pe.py build/modern/Release/gamemd-modern.exe
```

Windows 7 目标通过头文件宏、清单、YY-Thunks 和 PE32 GUI 子系统 6.01 设置。[验证脚本](tools/modern/verify_pe.py) 核对目标架构、操作系统与子系统版本、普通导入和延迟导入的 DLL、名称及序号，检查 Direct2D 依赖和残留的 Blowfish 加载路径。导入表检查不能代替在 Windows 7 上实际运行。光驱路径采用模拟介质目录测试，失焦用窗口消息测试。窗口版在独立桌面通过 `SetWindowPos` 跨越两块显示器，网络验证限于本机回环。实体光驱、手动拖动窗口、跨机器联机和外部在线服务仍需分别核验。

## 本次验证记录

这些测试使用本地安装的繁体中文资源。截图与运行日志仅存放在本机。发布包包含公开构建的程序和本地图标导入工具，游戏素材由玩家提供。

| 项目 | 在本机完成的检查 |
| --- | --- |
| 工程与发布 | VS 2026 正式版的 MSVC 14.52.37025，Win32 Release 和开启光盘及启动器检查的 Debug。在不含 `reference` 或原版文件的干净目录编译，并检查 Win7 导入、双版资源、归档、运算与显示。单独运行图标导入工具并核对输入文件未改变。逐字节对照本地两版对话框和共用菜单，检查提交数在 65535 和 65536 时生成的实际文件版本 |
| 正式版启动 | 默认名、混合大小写的 `game.exe` 和 `ra2.exe`、相反顺序的两个模式参数、分辨率优先级、缺资源重试与取消。空目录按运行说明只放入数据及运行库，分别完成首次启动、菜单往返和退出。仅有 RA2 的目录也完成构建与跨进程存读档 |
| 界面和显示 | 269 张地图预览和缩略图往返、9,690 条语言表记录、两版片头、640×400 到 3440×1440 的多种画布、焦点切换、跨屏移动、选图和随机地图。核对主菜单影片的循环及连续播放、RA2 设置页切换尺寸、玩家姓名列对齐、移动窗口后的下拉选项及单位状态条的实际像素。两版均验证苏军 800×600 删除确认、1920×1080 单档以及 3440×1440 双档 |
| 存档与战役 | 40 张不同的单人地图，包括 2 关训练、RA2 双方各 12 关及 YR 双方各 7 关。读回每关的自动档，比较推进 60 帧后的状态，另从新进程续关。测试占用、截断、损坏、旧格式、错版拒读和中途回滚 |
| 遭遇战 | 7 局各 7,200 帧，两版分别对阵美国、苏俄，资料片另测尤里，RA2 用两个固定种子复测坦克绕路及水面箱子。在第 5,400 帧保存，重启后对比状态和随机数调用的帧号 |
| 联机 | 不同版本互不可见。同版两端从大厅进入对局，测试客机失焦、最小化与手动 Esc，逐帧比较前 209 帧校验值和第 210 帧的终态。验证 `SAVEGAME.NET` 恢复前已发送的部署指令无须重发，重启后至第 150 帧同步。另用独立测试副本让主机或客机长时间切出，四组对局均逐帧校验至第 1649 帧，比较第 1650 帧的状态。合作战役按两版各自的关卡表验证 9 条战役共 35 关 |

战役测试通过脚本触发胜利，验证关卡次序、结算、进度和存档。没有人工通关全部关卡或逐帧复现原版程序，也没有验证每一种地图、模组和外部服务。其他测试边界见[原版玩法对照](PORT-RA2-GAMEPLAY.md)、[界面和显示](PORT-FIXES-UI.md)、[存档](PORT-FIXES-SAVE.md)与[联机](PORT-FIXES-LAN.md)。
