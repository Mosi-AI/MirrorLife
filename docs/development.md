# 从一个房间开始开发

[返回 MirrorLife](../README.md)　[轻量资产索引](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/v0.1.1/manifest.json)　[English](development.en.md)

用 Python 读场景、改动作，或用 C++ 复验回球，都能独立运行。要编辑 UE5 游戏，请先看下面的交付范围。

### 现在可以拿到什么

| 内容 | 文件与用途 |
| --- | --- |
| [Windows 0.2.1 Beta](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.2.1-Windows-x64.zip?download=true) | 8.05 GB 的离线试玩包，含完整别墅、标准和兼容两种启动方式。[操作说明](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md) · [校验值](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/SHA256SUMS) |
| [轻量 SDK](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip) | 148 KB，Python 和 C++ 示例，使用开发数据 v0.1.1。AI 协作请取整个 GitHub 仓库 |
| [UE 5.9 工程和 C++](../Unreal/README.md) | v0.2.1 的六个必装包共 7.03 GB，含室内外、材质、实机机器人、动作和原片栖雪。光照、天气和物理交互可改源码 |
| [原片栖雪](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true) | 六个必装包已含 `qixue-r23.zip`。单独安装用 `python tools/unreal.py --pack qixue-r23`。[角色说明与使用条款](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md) |
| 原始几何 | 可选 1.11 GB，`python tools/unreal.py --authoring`。含 2,765 个网格及布局、材质与接触数据。可导出 OBJ 或单独导入 UE |
| 室外与室内 | [建筑与庭院](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/residence.glb?download=true) 321.1 MB，[厨房](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/kitchen.glb?download=true) 71.5 MB，[琴房](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/recital.glb?download=true) 38.5 MB，[球室](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/table_tennis.glb?download=true) 20.7 MB。静态 GLB 之间有重叠，不能拼成完整室内 |
| 物件、材质与 USD | 25 件独立物件和 88 组 PBR 材质。`--pack usd` 下载 29 个 OpenUSD 文件与 264 张贴图。保留 `materials/maps/` 的相对位置 |
| 轻量住户示例 · v0.1.1 | `python tools/download_assets.py --pack residents` 提供 5 套开发版机器人与 6 段 60 Hz 仿真动作。此示例只提供栖雪的站位和机位 |
| 光照、天气、物理交互 | 在游戏中运行。静态文件只保留场景信息和部分估计碰撞、质量数据。SDK 含球路计算与独立巡扫示例 |
| 研究数据 | [6 次回球](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/trajectories/rally/README.md) 含 43 个仿真观测与 774 个重建帧，只有球的运动，独立于双机对打动画 |

### 升级已有的 UE 工程

仅适用于**完整安装且未修改的 v0.2.0 工程**。如果文件有缺失或改动，请保留原工程，另选目录克隆。

关闭虚幻编辑器。将工作区源码更新到 v0.2.1 后，在仓库根目录运行 `python tools/upgrade_unreal.py --dry-run`，核对清单后再运行 `python tools/upgrade_unreal.py`。轻量数据 v0.1.1 的 GLB、住户锚点和独立 SDK 保持原样。

### 先验证一次下载

从仓库根目录或 SDK 根目录执行。要求 Python 3.10+，无需第三方库。下列命令下载球室和回球样本，再离线复验每个文件的 SHA-256。

```bash
python tools/download_assets.py --pack table_tennis --pack rally --out assets
python tools/download_assets.py --pack table_tennis --pack rally --out assets --verify
python examples/load_scene/load_scene.py assets/scenes/table_tennis.glb --node RallyPlayingSurface --rally 0.023 -0.9508 0.02
```

第 35 号回球首个落台点的球心坐标为 `[23.7992, -6.25, 0.537]` 米。GLB 的世界坐标系为右手系，Y 轴向上。替换最后三个数，就能[检查另一个落点](../examples/load_scene/)。

`python tools/download_assets.py --list` 列出轻量包的所有分组，UE 配套包用 `python tools/unreal.py --list` 查看。`python tools/download_assets.py --pack all` 下载 396 份开发文件，约 806.61 MiB，跳过游戏。只需独立铜壶就选 `python tools/download_assets.py --pack objects`，模型在 `assets/objects/kettle.glb`。更多格式和依赖见[场景工具](../tools/scene/)。

### 改一帧动作

先运行[首页示例](../README.md#quick-start)。它默认读已生成的动画。要查看动作源数据，单独运行下面这条命令。

```bash
python examples/residents/replay.py --assets assets --clip tea --time 4.1 --slot 39
```

第 246 帧的 39 号部件在 glTF 空间的位置应约为 `[29.429331, 1.246519, 9.078994]` 米。RLC1 存储的是左手系、Z 轴朝上的世界位姿，位置以厘米计，四元数为 XYZW。要让改动出现在场景里，请按[导出 CSV、重建机器人动画、放回厨房](../examples/residents/)的顺序操作。每次导出使用新文件名。

### 编译仿真示例

要求 CMake 3.16+ 和 C++17 编译器。轻量 SDK 包含五项离线测试。完整仓库还会检查水粉画笔、换纸和重置，无需安装虚幻引擎或下载三维资产。

```bash
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

从[球路仿真](../examples/simulate_ball/)改变拍面角度，或用[回球复验](../examples/replay_rally/)比较误差。Windows 的 Visual Studio 构建通常把程序放在 `build/Release/`。

### 用 AI 助手继续开发

克隆完整仓库后，用 [$mirrorlife](../.agents/skills/mirrorlife/SKILL.md) 开始。编辑住宅、灯光和角色的专用入口见 [AGENTS.md](../AGENTS.md)。可以从下面的任务试起。

> 只用公开文件验证沏茶动作。先找到第 246 帧、39 号部件的位姿，再在新文件里把指尖沿 glTF 的 Y 轴向上移动 1 厘米。保留原始数据，检查修改前后的坐标差和相邻帧，输出一份可在 Blender 里对照的动画。不要把回放当成真实抓取成功。

### 许可

工程内第三方文件和放映厅媒体的使用范围见 [Unreal 声明](../Unreal/NOTICE.md)。自研代码使用 [Apache-2.0](../LICENSE)，请保留适用声明和 [NOTICE](../NOTICE)。自研开发数据按 [CC BY 4.0](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md) 授权，请署名 MirrorLife · Mosi-AI、链接许可并注明改动。第三方、品牌、展示媒体和 [Windows 程序](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/TERMS.txt) 适用各自条款。

了解[住宅里的实验与开发计划](inside.md)，或浏览[六个区域的 68 个视角](https://mosi-ai.github.io/MirrorLife/house/)。
