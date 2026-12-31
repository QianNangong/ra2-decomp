# 构建与运行

本分支以保留《红色警戒 2：尤里的复仇》原有体验为目标，直接构建 Win32 游戏程序。编译环境为 VS2026 正式版，运行目标为 Windows 7 及以上。VC6 二进制匹配方法保留在[原项目](https://github.com/gibbo101/ra2-decomp/tree/0a083716e9b68eeb72e203baa6ed2f28aae4c87f)和历史研究文档中。可在[修复说明](PORT-FIXES.md)查看现代化改造和行为变化。

## 下载运行

1. 下载[最新 Win32 压缩包](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip)和[对应的 SHA-256 校验文件](https://github.com/QianNangong/ra2-decomp/releases/latest/download/ra2-decomp-win32.zip.sha256)。在下载目录运行下方命令，核对输出与校验文件首列是否相同。
2. 将 ZIP 解压到一个新的可写目录。按包内 [PLAY.txt](tools/modern/PLAY.txt) 从自有游戏目录复制 `BINKW32.dll`、`RA2.TLB`、MIX、地图和语言文件。请保留原安装和存档。
3. 运行 `gamemd-modern.exe`，窗口模式加 `-win`。联机时可对照 `PLAY.txt` 末尾的源码提交号确认版本一致。

```powershell
(Get-FileHash -Algorithm SHA256 .\ra2-decomp-win32.zip).Hash
```

[Release Win32](https://github.com/QianNangong/ra2-decomp/actions/workflows/release.yml) 在每次推送到 `main` 时，逐个编译本次新增的提交。每个通过构建、PE 导入、运算内核、Blowfish 兼容性和显示测试的提交都有一份[正式发布](https://github.com/QianNangong/ra2-decomp/releases)，标签为 `build-提交号前12位`。各提交独立执行，只有发布时仍位于 `main` 顶端的提交会标为 Latest。重跑会跳过已发布的版本。需要原版资源的游戏内测试在本地执行。

## 从源码构建

安装 Visual Studio 2026 或 Build Tools 2026 正式版，选择 C++ 桌面开发、MSVC v145 x86/x64、对应的 ATL、Windows SDK 和 NuGet。还需要 Git 和 Python 3.11 或更高版本。构建机与运行游戏的最低系统要求不同。

在仓库根目录打开 PowerShell，运行

```powershell
.\build.ps1
.\build\modern\Release\gamemd-modern.exe -win
```

默认从仓库下的 `Command & Conquer Red Alert II` 读取玩家已有的游戏。其他位置可传入完整目录，例如

```powershell
.\build.ps1 -GameDir 'D:\SteamLibrary\steamapps\common\Command & Conquer Red Alert II'
```

首次运行从 GitHub 获取固定版本的 [OpenTS TibSun](https://github.com/OpenTS-Developers/TibSun/tree/dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4)，并通过 NuGet 还原 [YY-Thunks 1.2.3](https://www.nuget.org/packages/YY-Thunks/1.2.3)。离线构建需事先准备好 `reference/tibsun` 和 NuGet 包。工程优先使用 `include`，从 TibSun 补齐缺少的头文件到 `build/modern/include`。脚本在本地生成 Bink 导入库。若存在玩家的 `gamemd.exe`，仅以数据方式读取图标和光标，缺少该文件时仍可用 `-BuildOnly` 验证源代码构建。

构建脚本只读取安装目录，复制运行需要的资源与原版运行库到独立的输出目录。不会拷贝旧存档、启动器或第三方图形包装 DLL。已有的输出目录 `RA2MD.INI` 保留，新增或更新的同名资源可能被重新复制。自行修改资源前请留好副本。仅更新程序时可用 `-BuildOnly`。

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
- `-win` 或 `RA2MD.INI` 中 `[Video]` 下的 `Windowed=yes` 使用窗口模式。省略 `-win` 且设置为 `Windowed=no` 时使用无边框全屏。窗口按所在显示器工作区适配，支持跨屏拖动。两种模式都保留桌面分辨率。
- 主菜单、任务选择、遭遇战、选图与随机地图均以 **800×600** 排版。进入对局后读取 `ScreenWidth` 和 `ScreenHeight`，也可传入 `-1920x1080` 等分辨率参数。对局内 Esc 菜单使用对局画布。离开对局时先切回菜单画布，再重新布置资源。
- 彩色表面和混色按 32 位像素处理，原资源仍可用索引、调色板和阵营换色。深度、亮度和遮罩有各自的数据格式。C++ 绘制游戏内容，Direct2D 1.0 负责最终显示、等比最近邻缩放与黑边。点击位置按相同的显示区域反向换算。
- 战役和遭遇战失焦后进入暂停菜单，切回时点继续。联机失焦仍处理网络帧。具体修复见 [显示、界面与地图](PORT-FIXES-UI.md)。

## 存档和联机

新版沿用游戏原来的存档目录、扩展名和入口。手动存档仍为 `.SAV`。新文件按字段序列化，使用对象 ID 恢复关联。当前版本以 [savearchive.h](include/savearchive.h) 的 `save::Version` 为准。**原版及版本号不同的试验版存档均不兼容**。列表先检查文件头，完整数据检查在载入时执行。保存用临时文件写完后替换。已有对局在读档中途失败时尝试从内存快照恢复。

联机双方需要使用相同构建、资源和地图。新版局域网沿用游戏界面和指令队列，以 IPv4 UDP 传输。联机存档事件仍使用 `SAVEGAME.NET`，原多人界面没有新增读写按钮。详见 [存档格式和恢复](PORT-FIXES-SAVE.md) 及 [局域网地址与端口设置](PORT-FIXES-LAN.md)。

## 验证

运行游戏集成测试需要 Python 的 `pywin32`。在仓库根目录执行

```powershell
python -m pip install pywin32
.\build.ps1 -Tests -PlayerTests -GameTests -Movies -LanTests
```

| 参数 | 验证内容 |
| --- | --- |
| `-Tests` | PE 导入检查、C++ 运算与解码、内置 Blowfish 兼容性、Direct2D、像素运算、资源预览、存档字段、对象引用和本机 UDP 传输 |
| `-PlayerTests` | 对照正式 Release 的程序字节，运行独立副本，经过菜单、选图、遭遇战、实际存档、退出重开、从列表载入及无边框菜单。若有足够大的第二块显示器，窗口版会在此屏继续测试 |
| `-GameTests` | 独立桌面记录菜单提交帧、转场、滑块、选图和随机地图。覆盖 Esc、焦点、单档和双档删除、战役双方与遭遇战、跨进程读档续跑、失败保存和故障回滚 |
| `-Movies` | 包含 `-GameTests` 并完整播放开场标志和首次运行影片，检查解码后第一帧 |
| `-LanTests` | 两个独立游戏实例通过本机回环连接。开局、存档、分别部署、重启读档，对比至第 150 帧 |

正式版验证使用 `build/modern/Player`。带测试入口的程序与正式版分开编译。游戏日志、菜单计时与截图在 `build/modern/Smoke/evidence` 下按场景保存，截图来自成功提交的逻辑画布。删除存档测试每次新建私有目录，只删除测试自己创建的新档，另存截图至 `build/modern/Delete/evidence`。联机测试在 `build/modern/Lan/host` 和 `guest` 运行。请勿在以上目录存放个人存档。开发时可在已构建的对应目录上单独复测

```powershell
python tools/modern/smoke.py --mode menus --skirmish --resolution 1920x1080 --evidence skirmish
python tools/modern/smoke.py --mode random --extended --borderless --resolution 1366x768 --evidence random
python tools/modern/smoke.py --mode delete --resolution 3440x1440 --extended --evidence ultrawide --timeout 180
python tools/modern/smoke.py --mode suite --extended --timeout 240
python tools/modern/verify_pe.py build/modern/Release/gamemd-modern.exe
```

Windows 7 目标通过头文件宏、清单、YY-Thunks 和 PE32 GUI 子系统 6.01 设置。[验证脚本](tools/modern/verify_pe.py) 核对目标架构、操作系统与子系统版本、普通导入和延迟导入的 DLL、名称及序号，检查 Direct2D 依赖和残留的 Blowfish 加载路径。导入表检查不能代替在 Windows 7 上实际运行。光驱路径采用模拟介质目录测试，失焦用窗口消息测试。窗口版在独立桌面通过 `SetWindowPos` 跨越两块显示器，网络验证限于本机回环。实体光驱、手动拖动窗口、跨机器联机和外部在线服务仍需分别核验。

## 本次验证记录

在本机使用 VS2026 正式版完成了以下检查。日志和图像仅保存在本地构建目录。

- 从干净源码副本启动 `-BuildOnly`，自动下载指定修订的 TibSun 并还原 NuGet 包。Release、Debug 和同时启用光盘与启动器检查的配置均能编译和链接。前两者检查 374 项普通导入，开关全开时检查 377 项。三种构建均无延迟导入，也不依赖外部 Blowfish 组件。
- `-Tests` 验证运算、解码、显示、归档、网络和资源。地图预览及缩略图往返共 269 张，CSF 标签共 9,690 条。两段开场影片均播放到结束，解码首帧未检出绿屏。
- 正式版独立副本在第二块显示器完成遭遇战存档、退出、重启载入和返回菜单。双屏测试只移动私有桌面的游戏窗口，不移动用户的鼠标。
- 盟军和苏军战役、遭遇战三组跨进程读档在载入时分别核对 293、304、139 条状态记录，继续运行后分别核对 291、309、140 条。各组均与未中断的进程一致。存档被占用、数据截断、校验失败和读取中途发现非法计数的用例均通过。
- LAN 两端在第 16 帧保存，分别部署基地车，重启后重新读取联机存档并继续至第 150 帧。两端的 114 条状态记录及同步校验一致。
