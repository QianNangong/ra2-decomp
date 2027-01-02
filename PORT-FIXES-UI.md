# 显示、地图和联机修复

参考版本为 [Antares 9ae89e3](https://github.com/Phobos-developers/Antares/tree/9ae89e3296ac726b48863c634ea331e19eccf405) 和 [Phobos 34989b8](https://github.com/Phobos-developers/Phobos/tree/34989b89e98b7f20b80d896488457899657335cf)。下面列出在此源码中找到的对应缺陷。修复直接写入游戏与文件读写逻辑，运行时无需扩展 DLL 或地址钩子。

## 窗口、输入和界面

- [版本选择](include/game_edition.h)在载入配置、语言表和创建窗口前完成，按实际 EXE 文件名和从左到右的首个 `-RA2` 或 `-YR` 参数选择。命令行参数优先，忽略大小写。两版分别设置主窗口标题、类名、大小图标和光标。
- [对话框资源](src/resources/modern.rc)保留原版编号。58 个同号异版 YR 模板使用原号加 10000，38 个同号同内容的模板共用。`EditionResources::Dialog` 只在取模板时处理编号。控件 ID 和脚本中的对话框 ID 仍是原值。[资源校验](tools/modern/verify_artwork.py)覆盖 157 个模板、版本信息和两套图标、光标。
- 计分页按原图槽位计算军衔、统计和时间的位置，自动回归检查实际提交画面的八个文字区域。原版遭遇战保留原版的国家、颜色和随机出生点。资料片保留队伍和指定出生点等选项。原版选图和生成地图的预览不绘制资料片专有的编号。

- [Phobos 规划节点悬停修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L2816-L2838) 对应 `planmgr.cpp`。规划模式下，鼠标停在原节点时也会根据当前选择重新判断节点是否可用。只有悬停目标改变时才输出节点日志。
- `-WIN` 窗口可以跨显示器拖动，主窗口移动时沿用 Windows 提供的矩形。恢复窗口位置和更改尺寸时使用所在显示器的工作区，支持左侧、上方显示器的负坐标。缩放后按游戏坐标查找子控件，鼠标移出按钮后在黑边松开会取消点击。
- [RA2 主循环](https://github.com/RobinDigitalPro/ra2-1006-decomp/blob/f978f4eff2bba0fdb1ca53b79eedcae26879ee19/src/upstream/meastes/src/mainloop.cpp#L496-L505)和 [YR 主循环](https://github.com/gibbo101/ra2-decomp/blob/0a083716e9b68eeb72e203baa6ed2f28aae4c87f/src/mainloop.cpp#L454-L463)对本地和联机对局的处理一致。单人战役和遭遇战在失焦时等待，继续处理窗口消息，切回后自动推进。联机主循环只做短暂等待，继续收发命令并推进游戏帧。失焦释放鼠标捕获，不发送 Esc。玩家已打开的菜单会保留。
- [DirectSound 恢复](src/wpaudio/dsound_focus.h)检查主缓冲区的查询结果。设备丢失或重新播放时丢失缓冲区，每次激活最多尝试恢复一次，再检查状态。已在播放的缓冲区不会重新开始。模拟设备测试覆盖查询失败、恢复被拒绝、持续丢失及播放失败。两版窗口及无边框测试同时读取 DirectSound 主缓冲区的播放状态，失焦前和复焦后均为播放中。未录音或逐声道验证。
- RA2 读取 `RA2.INI`、YR 读取 `RA2MD.INI` 的 `[Video]` 分辨率，`Windowed=yes` 或 `-WIN` 进入窗口模式。`-1366x768` 等命令行分辨率优先。对局最小为 640×480，两个方向各不超过 4096，缺值或越界时 RA2 回退到 640×480、YR 回退到 800×600。自定义尺寸出现在设置列表中。窗口过大时按当前显示器工作区缩放，退出对局时单边尺寸变化也恢复菜单布局。
- [Antares 的分辨率与鼠标修正](https://github.com/Phobos-developers/Antares/blob/9ae89e3296ac726b48863c634ea331e19eccf405/src/Misc/Bugfixes.cpp) 对应 `mainopt.cpp` 和 `mouse.cpp`。菜单与游戏内设置共用分辨率列表，修正六组动画光标的起始帧和帧数。两种窗口模式都由 Direct2D 1.0 按原比例、最近邻采样显示。输入按实际显示区域换算，留黑区域不接受按下事件。
- [Antares 的侧栏提示长度修正](https://github.com/Phobos-developers/Antares/blob/9ae89e3296ac726b48863c634ea331e19eccf405/src/Misc/Bugfixes.Buffer.cpp) 对应 `sidebar.cpp`，避免长文本覆盖提示缓冲区。启动图和光标按资源所有权释放，借用的 MIX 数据由缓存管理。
- [Phobos 的菜单与光标修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp) 对应 `mouse.cpp`、`wwmous.cpp`、`scroll.cpp`、`building.cpp`、`house.cpp`、`object.cpp`、`techno.cpp`。车辆叠在墙面时禁止出售，防空建筑显示攻击光标。只有建筑放置成功才清理侧栏快捷键引用，转属或在地图外销毁对象时刷新侧栏。空对象上的成员调用改用静态入口。
- [Phobos 侧栏坐标](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Side/Hooks.SidebarGDIPositions.cpp) 和 [触发动作](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/TAction/Hooks.cpp) 对应 `radar.cpp` 和 `movie.cpp`。雷达与侧栏影片遵循阵营位置。动作 100 和 117 可在非战役模式播放影片。战役和遭遇战允许暂停，联机时避免单方解码进度暂停对局。

- RA2 的 640×400 键盘设置按类别下拉框实际高度给“描述”留出间距，只压缩说明区的可用高度。640×480 和大画面保留原布局。
- 地图和雷达光标按版别读取帧编号和动画间隔。RA2 保留 79 项光标定义，核弹、闪电、伞兵等光标使用基础版图集范围。测试会对照实际加载的图集检查两版各 11 项。

- RA2 的设置页在更改分辨率后恢复底图和控件，并重新测算标题及滑块位置。往返测试覆盖 640×480、800×600、1024×768、1280×720 和 1920×1080，也检查取消后的原尺寸。
- 遭遇战的玩家姓名框与下方电脑栏使用一致的左右边界。联机大厅检查玩家名、就绪框、国旗和国家栏的间距，换名后刷新显示。测试覆盖八个玩家位。

- [下拉列表](src/ownrdraw.cpp)只取 Windows 原生下拉框的高度。计算列表位置和可用行数时统一使用对话框坐标，防止窗口移到屏幕下方或副屏时把列表高度算成零。收起长列表时一起销毁滚动条，避免残留控件截走鼠标。回归测试移动窗口，切换两次电脑难度，再检查国家列表的上下滚动和关闭。

## 战场局部更新与遭遇战计分

[战场与侧栏](src/dsurface.cpp)分别保留地形、合成画面与主画面。每次绘制按 [8×16 像素的小块](include/frame_damage.h)记录可能写入的区域。下一帧先从地形页恢复上次的单位、文字和光标，再按原顺序绘制新的物体。地形遮挡、阵营换色、光照、阴影和混色仍使用原有深度与透明度缓冲区。SHP 在载入时检查压缩行，能确认覆盖整行的素材才可以复用检查结果。未验证的输入仍在绘制时逐行检查。

- [卷屏](src/tactical.cpp)在留有余量的位图中移动像素起点，保留重叠区域。侧栏和命令栏不随卷屏移动，新增的边缘重新绘制。每个画面保留自己的底部快捷栏，避免把空白的地形页底部当成已经画好的按钮。竖向抖动一停止就恢复快捷栏的高度，横向位移归零后再校正其位置。两个方向同时停止时只补画一次。镜头平移和爆炸抖动的位移可以叠加，抖动衰减、画面边缘的黑条和底部命令栏的裁剪按原版处理。直接写入主画面的光标和提示也会参与下一次恢复。
- [侧栏](src/sidebar.cpp)按实际变化的行复制。金额、提示色和图案不变时可复用资金栏，雷达关闭时可复用遮盖图。按钮、光标等覆盖了这些区域就会令相应缓存失效。资金音效和雷达状态照常更新。
- [建造栏](include/sidebar.h)按支持的画面高度为四个标签页分别分配按钮，滚动时多留一行。以盟军为例，2160 像素高时每页有 38 行、76 个按钮，原来的 60 个位置会越过本页边界。空格不读取建造项目，原有每页 75 个可建造项目的上限不变。
- [Direct2D](src/d2d_display.cpp)保留上一帧位图。按原尺寸显示时，卷屏只改变战场的取图起点，右侧和底部的固定栏仍在原处。读写越过位图边界时使用相同的分界线。缩放显示时，两张连续位图交替使用，在显卡上复制战场重叠区。只有固定区域发生变化时才同步该区域。窗口从原尺寸变为需要缩放时，重新上传一次完整画面。
- 相邻更新先合并为最多六个矩形。按原尺寸卷屏时再按取图边界拆分。卷屏时，新露出的竖条只有几像素宽。小矩形先逐行紧密排列，再传给 Direct2D，避免驱动按整屏跨度读取每一行。软件目标以及满宽或超过 1 MiB 的区域沿用原图的行距。输入、战场、侧栏和鼠标合成后再显示。图像没有变化时可以跳过重复提交。重建显示资源、更新面积过大、卷屏暂存失败或软件目标卷屏时整帧上传。
- 原尺寸和整数倍放大时，如果 Direct2D 能保留上次合成的内容、镜头不动且上传区域小于画面三分之一，最后一步也只重画这些区域。非整数倍缩放时，即使对整张位图设置裁剪，最近邻采样也可能选到相邻的像素。这时仍然局部上传，最后一步一次绘制整张位图。切换显示模式、窗口尺寸变化或重建设备后先完整绘制一帧。
- [窗口重绘](src/winstub.cpp)在战场已经显示时直接使用保留的主画面。窗口被遮挡后再次露出，无需再复制战场和侧栏，也不会为翻转鼠标图像等待 50 毫秒。菜单和视频仍各自处理重绘。
- [计分界面](src/ownrdraw.cpp)只给有文字的控件启动逐字显示定时器。空白玩家栏后来填入文字时照常启动。计分板按约 8 毫秒的时间预算处理一批消息，同一批更新的数字合并显示。即使还有计时消息等待处理，也能提交这一批的画面并继续处理音频。点继续后停止计分文字的定时器，以当前画面启动退场动画。原有字速、提示音和进出动画保留。遭遇战等待下一次消息时继续服务音频，键鼠输入能立即唤醒消息循环。
- [遭遇战](src/skirmish.cpp)在写入玩家选择之前清空整个槽位。原先只写国家、颜色、起点和小队等字段。复用内存中若留有观察者标记，RA2 和 YR 都可能跳过玩家的基地车和初始部队。单机遭遇战不经过联网大厅的槽位初始化，联机观察者仍由大厅设置。
- [胜负语音](src/house.cpp)仍会在结算前等播报结束，最多两秒。本地遭遇战在两次音频回调之间让出处理器。此等待与交战时的停顿分开记录。

### 定位卡顿

在可写的游戏工作目录运行 `gamemd-modern.exe -RA2 -PERFLOG` 或 `gamemd-modern.exe -YR -PERFLOG`，分别追加写入 `RA2-frames.log` 和 `YR-frames.log`。去掉参数即停止记录。日志的起始时间标为 UTC，耗时使用毫秒。各阶段存在嵌套，例如 `path` 可能包含在 `logic` 内，不能直接求和。

| 记录 | 含义 |
| --- | --- |
| `through` | 约一秒游戏循环的统计，包括推进帧数、提交次数、上传像素、最慢帧和各阶段均值。`submit_gap_ms` 和 `gap_at` 标出帧计时范围内完成两次画面提交之间最长的间隔及其帧号，实际显示还受桌面合成与刷新率影响 |
| `focus` | 失焦和恢复焦点时的帧号、处理耗时及失焦持续时间。单机失焦期间的等待另记为 `gap` |
| `message` | 字幕或消息增减的当帧和随后绘制变化的一帧。`message_add` 包括创建消息和提示音，`message_manage` 处理消息列表，`expired` 为移除条数，`message_draw` 包括绘字。达到长帧阈值时保留在 `slow` 或 `ending` 中。日志不存文字内容 |
| `slow` | 单帧用时达到 100 毫秒时记录每个阶段的总耗时与调用次数，包括绘制、寻路、语音、文件打开与读取、鼠标等待 |
| `gap` | 游戏循环计时区间外达到 100 毫秒的间隔，例如切到后台或打开菜单 |
| `ending` | 达到相同阈值的结束帧，单独列出，避免胜负播报拉低正常对局数据 |
| `score` | 计分板从创建到显示的耗时 `enter_ms`、显示期间消息循环最长间隔 `longest_pump_ms`、开始关闭到退场结束的耗时 `close_ms`。入场和退场包含原有的过渡动画 |

[遭遇战测试](tools/modern/benchmark.py)使用单独的桌面与数据副本，运行命令见 [README](README.md#verification-and-references)。RA2 默认使用岛屿之战 `MP02T2.MAP`，随机种子 1006，美国对冷酷苏俄。用 `--scenario contact` 在第 160 帧命令基地车向对方出发点行驶，`--order` 指定起步帧，`--target X Y` 指定地图格，`--stay` 让视角留在原地。检查 `frames.csv` 中的 `hp,x,y` 和日志的首次可见坦克记录，尤其要确认目标格没有被后建的建筑占用。双人 YR 测试默认使用首张可用地图，也可用 `--map` 指定文件名。

计分板压力测试可用 `--edition RA2 --scenario deploy --opponents 7 --map MP22S8.MAP --frames 740 --score early --score-stress --trace`。就绪后三秒内，测试版给每次计分文字绘制增加 1 毫秒等待，检查显示间隔与早退响应。`--score late` 会等到动画后再点继续。正式版没有这些人为延迟。

用 `--order 7200 --target 79 112 --frames 10600` 让基地车从右侧起点驶向中央山崖下的树林。用 `--scenario deploy --opponents 7 --pan --hover` 测试八人卷屏，建议 RA2 用 `--map MP22S8.MAP`，YR 用 `--map XDEATH.MAP`。第一个对手是冷酷苏俄，其余六个冷酷对手随机选择国家。

统计跳过前 25 帧。速度 6 不限制单机推进速率。独立桌面可能被系统视为遮挡，游戏循环吞吐量、Direct2D 提交次数和屏幕实际显示帧率应分开看。

- 用 `--shake` 在相同的游戏帧重复施加水平和垂直位移。`--toolbar` 会收起、展开快捷栏，并让游戏光标经过按钮。`--verify` 单独检查源画面的快捷栏是否全黑，在抖动结束时逐像素核对原位的整条快捷栏。测试还会在两帧之间触发窗口重绘，要求只提交一次且不重新上传像素。
- 用 `--offscreen-adapter 0` 或 `--offscreen-adapter 1` 在指定 DXGI 显卡上按游戏原分辨率离屏绘制。先查日志中的显卡名称。编号与主副屏没有固定对应关系。测试通过 Direct3D 11 创建共享表面，沿用游戏的 Direct2D 上传和绘制代码，限制未完成的绘制数量，跳过桌面合成和窗口缩放。显卡不可用时测试会报错。正式版继续使用 Direct2D 窗口目标，无需指定显卡。
- `--verify` 把每次局部复制与完整源画面逐像素对照，并在内存里重放纹理搬移和上传操作。配合 `--offscreen-adapter` 会额外读回实际显卡画面，核对每个像素的 RGB 分量。`tests/check_display.ps1` 还会读回 Direct2D 位图，覆盖水平、垂直、斜向平移和整帧回退。缩放测试分别使用默认设备和强制软件渲染，核对连续更新后的画面与完整重绘是否逐像素一致，并检查上传量和局部合成次数。
- 用 `--detail` 统计精灵、体素和压缩行绘制耗时。比较吞吐量时关闭 `--verify`、`--detail` 和 `--trace`。

## 地图、颜色与特效

- [Antares 小地图修正](https://github.com/Phobos-developers/Antares/blob/9ae89e3296ac726b48863c634ea331e19eccf405/src/Misc/Bugfixes.Minimap.cpp)、[Phobos 预览修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.UI.cpp) 和 [地形显示](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/TerrainType/Hooks.cpp) 对应 `preview.cpp`、`preview_codec.cpp`、`radar.cpp`、`cell.cpp` 和 `terrtype.cpp`。地图中 PreviewPack 可位于 Map 之后。预览检查尺寸、起点与压缩块边界，雷达锁成对释放，并遵守地形的 RadarInvisible。
- [Phobos 激光](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.LaserDraw.cpp)、[轨道炮](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Techno/Hooks.WeaponEffects.cpp) 和 [空袭标识](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Techno/Hooks.Airstrike.cpp) 对应 `laser.cpp`、`techno.cpp`。阵营色激光根据厚度衰减，建筑副武器使用实际开火武器的激光参数。轨道炮尊重建筑瞄准偏移与桥面高度，空袭指示线按较高端点决定深度。
- [Phobos 波束修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L1885-L1947) 对应 `polygon.cpp` 和 `wave.cpp`。声波和磁力束在发射点与目标水平重合时跳过该帧绘制，避免方向计算除以零。光栅化拒绝纵向折返的轮廓。长距离波束超过查表范围时按原函数求值，声波采样始终保留三像素边界，包括深度缓冲区滚动回绕时。
- `techno.cpp` 中的体素绘制跳过动画中零缩放的图层。建筑地基等到建造完成再绘制。

### 32 位光束与空中阴影

- `src/radbeam.cpp` 用完整的 `Pixel32` 传递辐射、超时空和磁力光束颜色。`src/radbeam_shape.cpp` 按完整距离分段，避免短距离除零、长距离平方溢出及逐段舍入造成的终点偏移。不再编译没有调用方的旧 RGB555 输出转换。VQA 里的 RGB555 和素材里的索引色只用于解码，彩色画布始终使用每像素四字节。
- `src/dsurface.cpp` 修复横向光束按两字节写入、强光溢出串色、抗锯齿交换相邻像素的问题。每个采样点单独读取对应的深度、亮度和背景，裁剪后仍按原线段插值。亮度 127 保持原色，拖尾透明度按 0 至 255 换算。微弱的红绿蓝分量也能参与叠加。
- 按 [Phobos 的飞行单位投影](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L2917-L2935)、[飞行兵过桥](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L1429-L1450) 和 [火箭俯仰角](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/TechnoType/Hooks.MatrixOp.cpp#L995-L1021) 调整阴影。飞机和火箭直接投影到地面或桥面，绘制期间不再改写对象高度和占格状态。非飞机单位使用 Fly 时保留自身离地偏移。喷气单位跨桥时检查桥向和相邻桥面，位于桥下时仍投影到地面。
- 按 [Phobos 的抬升阴影修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L2212-L2225) 和 [机身倾斜修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/TechnoType/Hooks.MatrixOp.cpp#L402-L447)，被磁力武器抬升的载具暂不复用悬浮高度缓存，喷气单位机身与阴影按当前倾角更新。`TiltCrashJumpjet` 在坠落状态生效，不再阻止正常飞行时显示倾斜。

`tests/display.cpp` 的 `CheckBeams` 已实测光束首尾、裁剪深度、水平与垂直光束、反向线段、独立滚动的深度和亮度缓冲、抗锯齿相邻点遮挡、单通道保留、高亮饱和、半透明拖尾和弱光。上述空中阴影代码已通过 v145 x86 编译，暂未逐帧核对过桥、抬升和火箭转向的实景。

### 调色板、光照与体素

- 参考 [Phobos 的场景光照](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Scenario/ScenarioLightingState.cpp) 和 [光源变化检查](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp)。`light.cpp`、`lightcalc.cpp`、`isotype.cpp`、`cell.cpp` 和 `taction.cpp` 分开保存相对色调与亮度。重染地图时保留局部光源，合并同地格的辐射更新，释放已无引用的地形转换器。核爆和心灵控制器的高度光照也用于飞机。
- 参考 [Phobos 的变色逻辑](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Techno/Hooks.Tint.cpp)、[墙体绘制](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/OverlayType/Hooks.cpp) 和 [矿脉调色板](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.VeinholeMonster.cpp)。车辆、步兵和伪装目标优先采用对应类型的调色板。墙体按所属方换色，缺少自定义调色板时继续使用默认方案。空袭着色只用于目标，铁幕和力场护盾分别选色。建筑动画保存所属建筑引用，飞行单位的附着动画随其改变图层，部署动画的影子落在地面。
- 参考 [Phobos 的半透明混色](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/BlittersFix.cpp) 和 [体素照明修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp)。普通及 RLE 精灵混色按 RGB 通道分别计算，25%、50%、75% 三档均避免相同颜色越混越暗。体素弹丸与动画使用车辆相同的双光源计算，体素弹丸支持 `AnimPalette` 及 `FirersPalette`。
- 车辆部件和缓存仅保存素材索引。车体、炮塔与炮管合并后一次换色为 32 位。已修复向单字节索引行写入四字节像素引起的战车条纹。RLE 缓存按每行实际压缩长度预留空间，空间不足时回滚整项，透明段与深度遮罩保持同步。

### 动画、伪装和资源生命周期

- 参考 [Phobos 的维修与出售模式](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/House/Hooks.cpp)。玩家只剩不计入建筑总数的科技建筑时，也可以切换维修或出售。观察者和已失败的玩家不能开启这两种模式。每个目标仍沿用原有的维修、出售资格检查。
- 参考 [Phobos 的飞行步兵阴影修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp)。飞行步兵处于隐形、进入隐形、解除隐形三种状态时都不画额外的地面阴影。编译时检查这三种状态及正常飞行和落地两种情况。
- Bink 标题动画可能先收到重绘消息，再收到第一帧的播放定时器。`bfiofile2.cpp` 现在先解码到 32 位缓冲区，再显示画面。重绘只复用最近解码的完整帧，跳转和循环时清除缓存及字幕进度，避免首次绘制读取尚未解码的 YUV 数据。
- 参考 [Phobos 的炮塔位置](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Unit/Hooks.cpp)、[炮管动画](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp) 和 [音效设置](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Rules/Body.cpp)。SHP 战车按车体朝向应用原有的单值 `TurretOffset`，炮塔起始帧取决于车体朝向数和行走帧数。地图覆盖单位配置时保留独立炮管动画。侧栏部署读取 `[AudioVisual]` 下的 `DeploySound`。
- 参考 [Phobos 的伪装与降落伞](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Techno/Hooks.cpp) 和 [军衔图标](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Techno/Body.Visuals.cpp)。按可见外形和阵营显示军衔，伪装成树的车辆不会向敌方泄露军衔。观察者以及能看见伪装闪烁的玩家保留真实单位标记。`[General]` 支持 `EnemyInsignia` 和 `DisguiseBlinkingVisibility`，后者可按国家覆盖。被超时空武器攻击的单位会在鼠标移开后收起血条。
- 参考 [Phobos 的尾迹](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/Anim/Hooks.cpp) 和 [体素动画坐标](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/VoxelAnim/Hooks.cpp)。尾迹继承动画、飞机或弹丸的所属方，体素动画使用当前位置生成尾迹。弹丸保留开火时的阵营引用，开火单位离场后仍能为尾迹和降落伞换色。降落伞使用 `ShouldUseCellDrawer=no` 时保留动画本身的调色板。
- 参考 [Phobos 的地形缓存修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Ext/TerrainType/Body.cpp)。地形、建筑、图标和选择标记区分共享 SHP 与自行读取的文件缓冲区。载入时校验 SHP 帧目录，重启任务时由缓存统一释放共享对象。存档不再写入本进程的图像所有权标记。地形与建筑复用同一套占地表，修正 3×5、4×2 等占地尺寸缺少结束标记的问题。

- 地形配置 `Foundation=0x0` 使用空的占地列表。非剧院覆盖物也可以按需载入 SHP。任务选择界面的多个字体实例分别持有各自的调色板转换器，避免销毁一个实例后影响另一个实例。建筑深度图 `BUILDNGZ.SHA` 在私有副本中校正深度，保留原始缓存数据。

## 文件和联机

- [Antares 的长列表、触发器和字符串表修正](https://github.com/Phobos-developers/Antares/blob/9ae89e3296ac726b48863c634ea331e19eccf405/src/Misc/Bugfixes.Buffer.cpp) 对应 `ini_text.cpp`、`ini.cpp`、`ccini.cpp`、`findmake.h`、`trigtype.cpp`、`tevent.cpp`、`taction.cpp` 和 `csf_reader.h`。动态读取完整行、末行及长列表。触发器检查项数和字段完整性，避免负计数死循环或部分初始化。CSF 一次读取，标签、文本、附加值及各长度均校验后再生效。
- 本次迁移另修正了 LZO 块读写、压缩流尾块和联机文件分块的长度处理。`combuf.cpp`、`connect.cpp`、`ipxgconn.cpp` 在拷贝前检查容量和排队索引。`sendfile.cpp` 检查来源、文件名、超时、重复确认及块号，完整写入临时文件后替换目标。
- 原版地图继续使用 RGB 三字节 PreviewPack。新版之间使用 RMP2 格式的 32 位缩略图与 RFT2 文件说明。每块最多 192 字节，16 位块号最多容纳 65,536 块。联机须使用相同新版。

## 复查

`python tools/modern/smoke.py --mode logic` 在对局中将玩家的计数建筑数临时设为零，切换维修、出售和旁观状态，并检查失败方无法进入出售模式。规划检查固定鼠标命中的节点，切换到使用其他计划的单位再恢复选择，验证悬停状态随之失效和恢复。

`tests/display.cpp` 的波束测试使用六顶点轮廓，覆盖发射点与目标水平重合时的折返形状、跨越画面顶边的有效形状及不可表示的右边界。测试检查输出行数与缓冲区末尾的哨兵值。

本机 v145 x86 已通过 `tests/check_display.ps1` 和 `--mode logic`。后者使用场景内两辆车验证节点悬停状态，日志包含 `TEST planning hover after selection change passed`。波束用例直接检查扫描行生成，尚未用实战录像复现移动目标与发射点恰好重合的画面。

`python tools/modern/smoke.py --mode movies` 使用实际游戏影片。测试在播放定时器前强制重绘，检查前五帧是否出现整帧绿色，且正常播放完两段影片。启动资源检查还会反复装卸 `PIPS.SHP`，测试截断文件、全部 22 类占地和伪装可见性配置。

窗口和焦点回归使用 `python tools/modern/smoke.py --mode focus`。加 `--borderless` 检查无边框模式，加 `--skirmish` 检查遭遇战。测试在独立的 Windows 桌面中向游戏窗口发送移动、重复失焦和恢复消息，检查菜单、捕获状态、音频锁、计时器及帧推进，并生成 `unfocused.png`。多屏用例传入跨屏、负坐标及主屏右侧和下方的矩形，实际物理显示器之间的拖动仍需在相应设备上复查。

在已生成依赖头文件的 v145 x86 开发者终端运行 `pwsh -NoProfile -File tests/check_display.ps1`。测试覆盖隐藏窗口 Direct2D 显示和调整大小、像素混色、视频行解码、深度与遮罩、视口与鼠标坐标、INI 长行、CSF、压缩和联机分块。SHP 读图测试覆盖截断的帧目录、负偏移、越界像素和未对齐的 RLE 行长度字段。

显示测试逐一核对 65,536 对分量在三档透明度下的结果，比较 513 像素宽的原始及 RLE 行在裁剪、遮罩和深度读写下的输出，验证 256 个索引压缩后占用 386 字节的缓存边界。另检查地图重染时的亮度归一化、光源衰减、波形多边形、无效分辨率和超大窗口。盟军首关实测已复查原先显示为彩条的九辆车。

运行 `python tests/check_map_previews.py` 会从工作区的游戏目录只读读取 MULTI.MIX、multimd.mix、language.mix 和 langmd.mix。也可用第一个参数指定游戏目录。资源通过内存传给测试程序。

本机已验证 269 张地图预览及缩略图往返、9,690 条原版 CSF 标签、2,500 项长列表、跨 64 KiB 的压缩流和异常输入。UDP 回环测试使用真实的游戏包结构与消息队列，逆序传输 84 块、16,125 字节的缩略图并核对像素，另检查重复块、截断块和容量不足。该测试未覆盖双机对局、串口硬件、真实 Windows 7 或所有地图与特效的逐帧画面对照。

## 暂停菜单、确认框和滑块

- `src/ownrdraw.cpp` 按命令 ID 排列局内右栏，避免系统字体改变对话框单位后按钮叠在一起。战役和遭遇战有五个上方按钮，继续任务在底部。设置、存读档和退出确认页将可见的内容作为一组放到左侧面板中央，隐藏控件不占布局空间。
- `src/txtlabel2.cpp` 在原生尺寸保留对应的 SHP，宽屏保留金属边框厚度和阵营徽标的长宽比，扩展背景并补齐底栏。YR 主菜单固定 800×600。RA2 按配置尺寸居中显示 640 或 800 宽的面板，`AllowModeToggle=yes` 时优先使用 640×400 提供的小布局。各类弹窗使用自己的模板尺寸和当前阵营的 SHP 计算位置，按钮点击范围与图像一致。
- `src/ownrdraw.cpp` 的滑块按当前控件宽度重算拖柄，数值区单独留出 50 像素。按下后保存抓取点，使用换算后的鼠标消息更新数值，拖出边界取最小或最大值，松开或失去捕获立即结束。资金按规则的下限和步进换算。开局时 `src/skirmish.cpp` 将界面速度反向映射到游戏计时档位。
- `src/options.cpp` 按完整类别名归类快捷键，初始选中第一条命令并显示相应说明和快捷键。`src/loaddlg.cpp` 在显示前隐藏只适用于局内的提示，按列表实际宽度给存档名称、遭遇战标记、本地日期和时间留出空间。新建存档位置始终排第一，即使已有档案的时间戳晚于当前时间。
- `python tools/modern/smoke.py --mode menus --skirmish --resolution 1920x1080` 通过实际窗口消息依次进入主菜单退出确认、取消、选项、键盘、遭遇战和局内菜单。`tests/game_checks.cpp` 核对按钮标题、命中控件、像素和页面返回路径，验证三条滑块拖至两端与中间时的数值和开局参数，随后恢复原设置。局内存档页面只进入和返回。没有可用存档时跳过局内读档和删除页。前端键盘页实测显示 6 个类别，首个类别有 8 条命令，点选第 2 条后显示对应的说明和快捷键，见 `shell-keyboard.png`。
- `python tools/modern/smoke.py --mode roundtrip --resolution 800x600` 在保存后重启进程，经单人游戏的载入页面找到 `smoke.sav`，先取消默认选中，再通过鼠标消息选择对应行和载入按钮。前端列表中心与左面板中心重合，见 `shell-load.png`。恢复当帧和继续运行后的状态分别与原进程比较。列表仅检查当前版表头，数据损坏的存档仍可能列出，载入时由存档模块校验正文。
- `python tools/modern/smoke.py --mode menus --resolution 640x480` 用战役界面复查低分辨率布局。退出确认页只验证返回任务，避免执行退出或重开战役。

本机 1920×1080 遭遇战测试中，退出确认框由裁切的 338×265 恢复为背景图的 454×328。局内退出提示中心与左侧面板中心重合。下列九次取值均由按住鼠标移动产生，测试同时确认数字可见，银色拖柄没有进入数值框。

| 滑块 | 左端 | 中间 | 右端 |
|---|---|---|---|
| 速度显示值 | 0 | 3 | 6 |
| 对应的游戏计时档位 | 6 | 3 | 0 |
| 初始资金 | 5000 | 7500 | 10000 |
| 初始部队 | 0 | 5 | 10 |

## 自订地图与随机地图

- 选图、预览和出生点读取共用本地文件、MIX 和备用介质的查找顺序。浏览时不为缺失的预览反复弹框，确认选择后才提示重试或取消。取消保留原模式、列表行和地图。遭遇战打开前检查上次的地图与模式是否有效，必要时选取该模式可用的地图。测试将同一张地图放到模拟介质，核对文件长度、预览和出生点，随后模拟在确认前移走文件，验证在提示中取消后选图页仍可用。

- `src/multiplayer.cpp` 显式传入地图名称和对应对象。`src/ownrdraw.cpp` 的自绘列表按 Windows 滚轮设置滚动，触控板产生的小步长可以累积。滚动条与可见行同步，原选中项不变。文本截断为省略号时保留缓冲区终止符，列宽不会越过列表右边缘。
- `src/mapgen.cpp` 的预览只记录影响地图初始化的气候、宽度、高度和人数。地图种子文件和存档列表支持完整的 Win32 文件名，重新载入时检查人数、地图尺寸、气候及各项范围。光照或植被配置缺少某一列时采用安全的默认值。缓存清理只定位到 `rmcache` 下的地图预览文件。
- 随机抽样不再改写地图第一个格子。清理保留区时按当前格子下标清理，陆地、湖泊和矿区扩散限制队列容量。多块陆地各自分配出生点，不覆盖已分配给其它玩家的位置。候选格不足时查找其余有效格，无法生成时结束本次预览并恢复编辑。载入对局时由场景加载流程报告失败。
- `--mode menus --skirmish` 实测 104 行地图名称与相应地图对象一致。进入随机地图后取消，返回的第一帧已有地图名和预览。滚轮两个半格向下再一个整格向上，顶部行号依次为 0、0、3、0。截图见 `map-returned.png` 和 `map-scrolled.png`。
- `--mode random --borderless --resolution 1366x768` 在双人地图上从预览进入遭遇战并返回。`--mode random --extended` 在同一窗口先生成双人预览，再改为夜间、雪地、超大地图和八人。实测第二次预览有 8 个不同的出生点，确认地图后，实际对局中的 8 个地标坐标均与预览相符。截图见 `random-first-preview.png` 和 `random-preview.png`。
- `--mode logic` 在测试目录独立写入超过 32 字符文件名的地图种子，实测中文说明、列表文件名和越界配置检查通过，临时文件已清除。

## 页面切换的动画与间隔

主菜单、单人和动画及制作人员页面共用当前菜单的播放器。旧页面销毁时只解除控件绑定，下一页继续取帧。侧栏的同步动画循环会按影片自身时钟推进，避免等待窗口计时器。设置等不显示标题影片的页面暂时挂起播放，离开菜单后释放播放器。切换大小布局时选择对应的 `Ra2ts_s` 或 `Ra2ts_l`。主菜单和全屏 Bink 影片保留失焦暂停、切回续播的行为，对照 [RA2 影片实现](https://github.com/RobinDigitalPro/ra2-1006-decomp/blob/f978f4eff2bba0fdb1ca53b79eedcae26879ee19/src/upstream/meastes/src/bfiofile2.cpp#L284-L299)和 [YR 影片实现](https://github.com/gibbo101/ra2-decomp/blob/0a083716e9b68eeb72e203baa6ed2f28aae4c87f/src/bfiofile2.cpp#L264-L279)。

RA2 小尺寸菜单侧栏使用 15 帧，其余布局使用 18 帧。每帧间隔均为 30 毫秒，出场和入场各约 450 或 540 毫秒。转场时一起提交侧栏动画和正在播放的标题影片。页面之间保留上一页最后的画面。下一页准备好首帧、标题和控件之后才开始入场。自绘控件在视图准备期间不单独提交空背景。遭遇战页先选好模式和颜色，再一次性填入玩家选项，减少重复清空和添加下拉框内容的时间。

[菜单检查](tools/modern/menu_trace.py) 从 `menu-frames.csv` 中读取每帧的提交时间和左右区域指纹。测试覆盖主菜单、动画及制作人员、单人、战役选择、选项、键盘、遭遇战、自订地图和随机地图。检查每个动画步骤都提交画面，左右区域有变化，直接返回上一级时影片帧号连续，间隔内没有额外的清空帧。扩展战役菜单测试还会等影片自然循环。日志分别记录出场、间隔、入场三段时间，间隔受机器负载影响。动画节奏依据[原始实现](https://github.com/gibbo101/ra2-decomp/blob/0a083716e9b68eeb72e203baa6ed2f28aae4c87f/src/ownrdraw.cpp)，没有用零售程序做同机逐帧计时对照。

本轮分别验证两版的战役、遭遇战和随机地图切换，另以 `--edition RA2 --mode menus --mode-toggle --skirmish` 复测小尺寸的键盘、选图与返回。检查程序能识别出入场漏帧和间隔内额外提交的空画面。具体耗时请看当次日志的 `out`、`gap`、`in` 三列。

## 局内删除和覆盖确认

两版都按 288 号消息框模板显示提示。原来的 `Darken_Surface` 会重画中性的红色世界地图和外框。`src/ownrdraw.cpp` 在独立画布上完成这一步，暂停父页重绘，然后叠加居中的阵营面板。文字左对齐，位于面板上方。“是”和“否”使用模板规定的右下角上下两行。实际绘制和鼠标命中使用同一组位置，按贴图尺寸适配 Windows 字体与 DPI。

`--mode delete` 在独立目录经界面完成保存、覆盖、取消删除、确认删除和继续任务。`--soviet --resolution 800x600` 复测苏军首关，1920×1080 用单档，3440×1440 加 `--extended` 用双档。测试校验取消时文件不变、删除一份后保留另一个文件并选中、删除最后一份后回到游戏。可对照 `delete-page.png`、`delete-confirm.png`、`delete-restored.png`、`delete-remaining.png`。

两版都验证了盟军和苏军确认框。取消后的画面与原存档页一致，再次打开时也与第一次相同。旧画面只供返回时恢复，弹框周围不会露出列表、旧按钮或重叠的阵营图案。

## 双显示器复测

[正式版测试](tools/modern/player_test.py) 在私有桌面把游戏窗口从横坐标 0 到 1920 的显示器移到 1920 到 3840 的显示器。主菜单、选图、遭遇战、保存、重启载入和退出确认时均检查所在屏幕。两轮进程通过鼠标消息操作控件并正常退出。测试还在 [focus.cpp](tests/focus.cpp) 通过 `WM_MOVING` 验证左侧、上侧和跨边界的移动矩形不会被钳回主屏。
