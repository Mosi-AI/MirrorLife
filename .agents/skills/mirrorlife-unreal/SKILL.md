---
name: mirrorlife-unreal
description: 编辑 MirrorLife 的 UE 5.9 住宅、摆放、碰撞和 C++ 玩法，生成本地可玩的场景副本或验证 Win64 构建。Use for the editable MirrorLife Unreal project, runtime world edits and play tests.
---

# 修改 MirrorLife 的住宅

按[工程地图](../../../docs/engine-map.md)定位数据和代码。从仓库根目录执行命令。首次安装和打包见[工程说明](../../../Unreal/README.md)。

## 选择改动落点

- **只看布局**　用 `tools/editor/menu.py` 建独立编辑关卡。该关卡的物件仅在编辑器中显示。检查保存、重开与所改物件的变换。
- **在游戏中移动摆件**　先用 `world_edits.py plan --rows` 配合原始 `world.json` 和网格名找编号。同名物件可能有多个。看清 `EDIT` 标记，参考[现有补丁](../../../tools/editor/fork.json)，把全部改动一次应用到原始数据。补丁填写最终位置（米）和最终偏航角（度），编辑器位置用厘米。
- **改交互或光照**　先查 `QilanPawn.cpp` 中的启动、输入和机位，再进入对应子系统。调整网格前核对引用、材质与碰撞。用同一机位和时刻比较前后效果。

## 验证与交接

1. 布局补丁用 `apply --paired` 输出到新的 `Unreal/Saved/MirrorLife/Worlds/<名称>`。只允许已映射的 45 件摆件水平移动至多 3 厘米、偏航至多 15 度。超出这个范围时，另核对碰撞、驱动与依赖。
2. 核对变化的对象编号和位姿，运行对应测试。改 C++ 后重编 `QilanEditor`。本机开发版用 `-MLWorld=<名称>` 加载场景副本，在日志中确认 `MIRRORLIFE_WORLD` 和 `QILAN_READY`。
3. 去掉 `-MLWorld` 可对照基线。说明验证过的画面、接触或动作，保留未测项。只有文件测试时，请明确实机效果仍待验证。
