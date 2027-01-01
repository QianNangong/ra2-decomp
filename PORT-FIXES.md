# 现代化改造与游戏修复

本分支分别保留《红色警戒 2》1.006 和《尤里的复仇》1.001 的资源、规则、操作和战斗节奏。原项目的二进制研究记录见[项目历史](docs/PLAN.md)。这里的改动以游戏行为为依据，开发和验证方式见[构建指南](MODERN.md)。

## 修改范围

| 玩家遇到的问题 | 修复记录 |
| --- | --- |
| 两版的规则、阵营、采矿、建造、AI、触发器和作战区别 | [1.006 玩法对照](PORT-RA2-GAMEPLAY.md) |
| 画面颜色、视频首帧、菜单转场、弹窗、选图和焦点 | [显示与界面](PORT-FIXES-UI.md) |
| 登船、桥面占用、移动倍率、部署、跳跃喷气和飞机返航 | [移动与飞行](PORT-FIXES-MOVEMENT.md) |
| 读档后对象引用和任务状态错误，异常文件和写入失败 | [存档与触发器](PORT-FIXES-SAVE.md) |
| 联机发现、版本检查、事件传输、重新载入联机存档 | [局域网使用与验证](PORT-FIXES-LAN.md) |

参考版本为 [Antares 9ae89e3](https://github.com/Phobos-developers/Antares/tree/9ae89e3296ac726b48863c634ea331e19eccf405) 和 [Phobos 34989b8](https://github.com/Phobos-developers/Phobos/tree/34989b89e98b7f20b80d896488457899657335cf)。对照两者记录的故障，在本仓库相应的 C++ 路径中修复。以下列举已处理的原版问题和移植中发现的问题。两项目的扩展配置、新单位能力、第三方 DLL 注入和依赖其他模组的行为未纳入。这里只列入有对应实现的项目，不代表其全部改动均已合并。

## 作战、控制与建筑

- **目标与武器**　[武器选择](src/techno.cpp)检查武器下标、弹头和目标能力。主副武器均能对空时保留可用的主武器。开放式运兵车根据乘员实际使用的武器判断射程。修正距离计算中的整数溢出、枪口位置、连发、驻军开火点和超过十人的枪口闪光。[弹体](src/bullet.cpp)保留空爆子弹的武器关联，处理激光、电弧、辐射束与粒子效果。参见 Phobos 的[乘员射程和防空判定](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/docs/Fixed-or-Improved-Logics.md#L70-L94)与[空爆效果](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/docs/Fixed-or-Improved-Logics.md#L151-L171)。
- **空袭**　[空袭控制器](src/airstrike.cpp)区分建筑自己发起的任务和别人对它的指示。两次空袭同时标记同一座建筑，移开一个指示器时仍保留另一个任务的标记，最后一次结束后才清除。读取已登记的任务确定当前目标，避免存入第二份容易失去同步的记录。参见[空袭目标和着色](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/docs/Fixed-or-Improved-Logics.md#L207-L208)。
- **心灵控制与超时空武器**　[控制管理器](src/capturemanager.cpp)在车辆与建筑形态转换时保留最初所属方和控制节点。无限控制和单目标控制分别判断。控制结束或对象销毁时清理关联。[超时空武器](src/temporal.cpp)检查目标是否可被抹除，解除双方引用，避免抬升、运输和抹除重叠时递归清理或保存失效对象。参见 [Antares 的目标检查](https://github.com/Phobos-developers/Antares/blob/9ae89e3296ac726b48863c634ea331e19eccf405/src/Misc/Bugfixes.cpp#L89-L104)和 [Phobos 的控制能力修正](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/docs/Fixed-or-Improved-Logics.md#L44)。
- **死亡与治疗**　[对象伤害](src/object.cpp)和单位伤害入口拦截重复死亡，区分正常坠毁和磁力抬升。在 `CanC4=no` 的建筑上，伤害衰减到零时仍按原规则扣一点血，负伤害可以正常治疗。[步兵](src/infantry.cpp)在空中受到 `InfDeath=9` 的伤害时不再无条件免疫。病毒效果引用缺失时跳过相应粒子。参见[负伤害](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/docs/Fixed-or-Improved-Logics.md#L102)和[空中步兵](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L1047-L1048)。
- **维修**　[维修费用](src/techtype.cpp)保留原来的整数计价。总生命值低于单次修复量时按一步计算。维修和自愈至少间隔一帧，极大修复量也只加到生命上限。维修厂按车辆的实际进入许可判断。参见 [Phobos 维修费用](https://github.com/Phobos-developers/Phobos/blob/34989b89e98b7f20b80d896488457899657335cf/src/Misc/Hooks.BugFixes.cpp#L3558-L3571)和 [Antares 维修厂检查](https://github.com/Phobos-developers/Antares/blob/9ae89e3296ac726b48863c634ea331e19eccf405/src/Misc/Bugfixes.cpp#L445-L455)。
- **建筑指令与升级**　[建筑逻辑](src/building.cpp)把设定主要工厂与释放乘员的命令分开。驻军出口被堵时保留未能离开的成员。建造、拆除和出售升级时分别处理安装数量、图像槽位、通电动画和间谍卫星效果。多人游戏的黑幕生成与卫星显示使用同一套地图边缘限制。

## 资源和底层运行

- 原有独立汇编与内联汇编改为 C/C++，用[运算和解码测试](tests/portable_kernels.cpp)、[像素测试](tests/display.cpp)与[实机资源检查](tests/game_models.cpp)验证。显示像素使用 32 位，索引色资源、深度、遮罩与亮度按各自含义处理。Direct2D 的窗口与设备资源由窗口线程管理。
- [本地文件和 MIX](src/ccfile.cpp)优先于备用介质。启动器与启动光盘检查可以单独启用。必需文件缺失时可以重试或取消。MIX 读取在进程内使用 [Blowfish](src/blowfish.cpp)，参照 [Phobos 原有实现](https://github.com/Phobos-developers/Phobos/tree/34989b89e98b7f20b80d896488457899657335cf/src/Blowfish)。[兼容性测试](tests/blowfish_compat.cpp)覆盖已知输入输出和读写分块。
- 存档与网络都校验版本和游戏模式。保留两版各自的存读界面和命名方式，存档与进度分开放在 `Saves\RA2` 和 `Saves\YR`。完整说明见[保存格式](PORT-FIXES-SAVE.md)与[联机协议](PORT-FIXES-LAN.md)。

## 如何验证

运行 `.\build.ps1 -Tests -PlayerTests -GameTests -Movies -LanTests`。正式版副本验证实际游戏入口、菜单操作、正常退出和跨进程读档。测试版在独立桌面运行，使用[场景内检查](tests/game_checks.cpp)验证射程、控制权移交、驻军、重叠空袭、维修、伤害和升级。测试中还比较两次进程的恢复状态、继续运行后的对象记录与随机序列。

这些检查覆盖指定场景和边界输入。完整战役、每种武器的全部组合和所有地图没有逐一通关实测。尚需补充的实机验证见[构建指南](MODERN.md#验证)。
