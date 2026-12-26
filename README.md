<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="345" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>A Living World for Humans and Robots.</strong><br>人类与机器人共同生活、学习和演化的世界</p>
<p align="center"><strong>简体中文</strong> · <a href="README.en.md" lang="en">English</a></p>

<p align="center"><a href="https://huggingface.co/datasets/umiskky/RobotLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true"><strong>免费下载 Windows 试玩版 · 7.47 GB</strong></a> · <a href="https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1">安装与操作</a> · <a href="https://huggingface.co/datasets/umiskky/RobotLife-Assets">3D 开发资产</a> · <a href="#quick-start">运行代码示例</a> · <a href="NOTICE">署名与许可</a></p>

<p align="center">
  <a href="docs/media/residence.mp4"><img src="https://github.com/user-attachments/assets/2ce4fe18-28fe-467a-9709-e0ba6f2b7159" width="23%" height="68" alt="项目预告"></a>
  <a href="#tour"><img src="https://github.com/user-attachments/assets/5005cff8-52c2-452e-91f9-b68a4c085c3d" width="23%" height="68" alt="住宅导览"></a>
  <a href="docs/media/seasons-day.mp4"><img src="https://github.com/user-attachments/assets/3a3518b6-bcd2-489f-a785-2bfbb8f9f701" width="23%" height="68" alt="四季短片"></a>
  <a href="docs/media/simulation.mp4"><img src="https://github.com/user-attachments/assets/4e5a9256-2c75-4df7-9d81-17ba73e83611" width="23%" height="68" alt="交互演示"></a>
</p>

**昨天，你靠一记下旋球赢了机器人。几天后再上线，这一招还管用吗？**

我们正在构建 MirrorLife，一个持续演化的世界，让人类参与其中，让机器人从经验中学习，让智能体自主安排生活。

第一站是一栋住宅。我们希望玩家能和机器人一起准备早餐，研究者能让同一个清晨重来上千次。

[![《再挤一挤》预告，跟着机器狗走进客厅，拍一张全家福](https://github.com/user-attachments/assets/b06d9c8f-94a2-4370-a088-a5955b1e2755)](docs/media/residence.mp4)

<p align="center"><sub><a href="docs/media/residence.mp4">《再挤一挤》 · 点击观看 4K 预告片</a></sub></p>

## ✨ 核心特点 <sub>Key Features</sub>

### 🖐️ 万物可交互 <sub>Interactive World</sub>

据团队估算，住宅原型中约 **80%** 的环境对象可交互。提壶、接水、加热，这几个动作既能用来泡茶，也能用来准备早餐。

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/kitchen-motion.webp"><img src="https://github.com/user-attachments/assets/dc73de50-6d4e-4c8f-87db-8784357aa076" width="100%" alt="机器人把铜壶放上灶台 · 4K 动图"></a></td>
    <td width="50%" align="center"><a href="docs/media/utility-motion.webp"><img src="https://github.com/user-attachments/assets/7ccd0f7d-5968-476a-a7bf-b510cf7d5012" width="100%" alt="水电气总控 · 4K 动图"></a></td>
  </tr>
</table>

模拟停电时，地下的增压泵停转，进水流量从每分钟 **7.32 升** 降到 **4.64 升**。接满同一壶水，机器人得多等一会儿。

### ⚛️ 物理仿真 <sub>Physics-Based Simulation</sub>

拍面再打开两度，能接住这记下旋球吗？我们希望玩家能在 VR 里试一拍，研究者能在 GPU 上并行测试上千种挥拍动作。

<p align="center">
  <a href="docs/media/site/rally.mp4"><img src="https://github.com/user-attachments/assets/084ce812-99f4-41f9-b05e-05fcd8c614e0" width="760" alt="两台机器人隔网对打 · 观看 4K 短片"></a>
</p>

### 🤖 具身智能体 <sub>Embodied Agents</sub>

想象一下，你下线后，机器人复盘了昨天的比赛，约栖雪陪它练习接下旋球。栖雪答应了，但想先弹完昨天没练熟的那一小节。

<p align="center">
  <a href="docs/media/piano-motion.webp"><img src="https://github.com/user-attachments/assets/57038f56-4dc3-4334-abfe-aaccaff245f7" width="760" alt="栖雪在琴房演奏 · 查看 4K 动图"></a>
</p>

几天后你再发同样的球，它已经能把球送回你的反手位。**你离开了游戏，但世界仍在继续。**

## 🧩 系统架构 <sub>Architecture</sub>

住宅原型由 **UE5 和 C++** 驱动，通过 Pixel Streaming 2 和 WebRTC 支持浏览器实时交互。我们的目标是让游戏与机器人训练共享世界状态和物理规则。

[![查看五层架构图 · 用户交互、智能体决策、感知与控制、物理仿真、世界状态](https://github.com/user-attachments/assets/b10639be-1fd8-43b2-9140-5948adc66d33)](docs/media/world-architecture.svg)

<details>
<summary>🏓 从练球计划到回球落点</summary>

我们计划为每位居民提供独立的 Agent Harness。大语言模型结合长期记忆安排练习。球一发出，视觉语言动作模型（VLA）和控制策略根据图像、触觉与关节状态调整步伐和拍面。物理引擎算出的落点，既是玩家看到的结果，也是机器人调整下一拍的依据。

我们计划用 OpenUSD 描述资产、空间关系和物理属性，用 Newton 与 NVIDIA Warp 加速动力学计算和并行仿真。每个自由度由一个求解器更新。

</details>

## 🏡 第一个世界 <sub>The First World</sub>

住宅和庭院占地约 **1,687 ㎡**，地上、地下各两层，五站电梯直达屋顶露台。同一座庭院，从春晨到冬夜。

[![春晨到冬夜，观看 20 秒短片](https://github.com/user-attachments/assets/65efbbd0-bb00-43c2-b7a4-7b6278a4ddbc)](docs/media/seasons-day.mp4)

<a id="tour" name="tour"></a>

<details>
<summary>🗺️ <strong>住宅导览</strong> · 6 个区域，68 个视角</summary>

[![同一机位拍下春日清晨、夏日正午、秋日傍晚和亮灯后的冬夜](https://github.com/user-attachments/assets/7b82ab86-e3bf-43c8-9f60-301b74175849)](docs/media/seasons-grid.webp)

点击区域查看平面图和编号实景。家具与植被位置仅作示意。

| 区域 | 主要空间 | 动图 |
| --- | --- | --- |
| [庭院](docs/house/garden.md) | 草坪、泳池与水景 | [四季](docs/media/seasons-grid.webp) |
| [一层](docs/house/ground.md) | 客餐厅、长辈套房与家政区 | [客厅](docs/house/ground.md#lounge) |
| [二层](docs/house/upper.md) | 卧室、书房与南廊 | [主卧](docs/house/upper.md#suite) · [书房](docs/house/upper.md#study) |
| [屋顶](docs/house/roof.md) | 露天餐桌与观景区 | — |
| [B1](docs/house/lower.md) | 车库、工坊与设备间 | [水电气](docs/media/utility-motion.webp) |
| [B2](docs/house/deep.md) | 运动、影音与休闲 | [影音](docs/house/deep.md#play) · [泳池](docs/house/deep.md#pool) |

📐 [建筑图 A-02 · 平面与南立面](docs/media/a-02.png)　按图纸外轮廓计算，一层主体约 **240 ㎡**，二层约 **160 ㎡**。

</details>

## 🤝 人机交互 <sub>HRI</sub>

同一杯咖啡，横移 **6.4 厘米**。在住宅仿真中，慢慢移动一滴没洒，快速移动却洒出约 **24 毫升**。

我们希望玩家能用动作捕捉和力反馈手套示范如何稳住手腕。研究者可以回到拿起杯子的那一刻，换一套控制策略，比较耗时和洒出的水量。

<a id="quick-start"></a>

## 🚀 快速体验 <sub>Getting Started</sub>

### 在 Windows 上逛完整别墅

**[下载 Windows x64 免费测试版 · 7.47 GB](https://huggingface.co/datasets/umiskky/RobotLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true)**　[版本说明与校验值](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1) · [使用条款](https://huggingface.co/datasets/umiskky/RobotLife-Assets/blob/main/playtest/TERMS.txt)

完整解压 ZIP，双击 `MirrorLife.exe`。保留同级的 `Engine` 和 `Qilan` 目录。场景、声音与运行库随包提供，无需安装 UE 编辑器。建议预留 18 GB，使用支持 DX12 和 Shader Model 6 的显卡。

从庭院推门进屋，按 `Esc` 打开别墅导览，或按 `Shift + 1–6` 拜访年糕、栖雪、阿木、芝麻、小满和球房里的来来与回回。按 `H` 查看操作。你可以在琴房接手钢琴，去屋顶操控无人机，到地下球房上场试打。

[![MirrorLife 中文主菜单和完整 3D 庭院，点击进入测试版说明](docs/media/windows-villa.png)](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1)

### 让阿木在厨房里动起来

只需要开发示例，可[单独下载 SDK · 148 KB](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip)，解压后在 SDK 根目录运行下方命令。

安装 Python 3.10 或更新版本，在仓库根目录运行以下命令。示例只使用标准库，约需下载 106 MiB。把生成的 `kitchen.glb` 导入 Blender，切到场景相机并播放时间轴，就能看到阿木在灶台前伸手握壶。

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen.glb
```

用 `python tools/download_assets.py --list` 查看各组的下载大小。下载器逐项检查 SHA-256，保留已修改的本地文件。`--pack all` 获取全部开发数据，跳过 Windows 试玩包。

| 你想做的第一件事 | 起点 |
| --- | --- |
| 查看球台尺寸和回球落点的世界坐标 | [读取 GLB 与机位](examples/load_scene/) |
| 换掉茶壶，或导入 OpenUSD 场景 | [场景转换、检查和渲染](tools/scene/) |
| 修改一段动作，或让扫地机绕开障碍 | [动作读写、场景拼合与巡扫](examples/residents/) |
| 改变拍面角度，看看球能否过网 | [C++17 球路仿真](examples/simulate_ball/) |
| 从场内观测复验六次回球 | [回球复验与数据](examples/replay_rally/) |

### 编译仿真示例

准备 CMake 3.16 以上版本和 C++17 编译器。以下示例与测试可以离线运行。

```bash
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

在 Windows 的 Visual Studio 构建中，运行 `.\build\Release\simulate_ball.exe --stroke normal --spin-rps 12 --angle 12`。把最后的 `12` 改成 `10`，对比球的过网高度。使用单配置生成器时，可执行文件在 `build/` 内。

### 浏览展示站

本地打开 `docs/index.html` 进入展示站，或打开 `docs/house/index.html` 查看[住宅导览](#tour)。选择房间编号，按左右方向键切换，点击画面放大。展示站、导览和[动图预览](docs/media/preview/)可离线查看。

**住宅短片**　[四季与昼夜 · 20 秒](docs/media/seasons-day.mp4) · [《再挤一挤》预告](docs/media/residence.mp4) · [交互演示](docs/media/simulation.mp4)

**机器人演示**　[草坪上的四足机器人](docs/media/site/meadow.mp4) · [放壶与点火](docs/media/site/kettle.mp4) · [乒乓球对打](docs/media/site/rally.mp4)

## 🧭 发展路线 <sub>Roadmap</sub>

| 阶段 | 进展与目标 |
| --- | --- |
| 已完成 | 住宅原型、四季昼夜、家电联动、浏览器实时交互与 68 个视角导览。 |
| 开发中 | 改进物体接触、液体和织物仿真，验证角色动作和力反馈手套设计。 |
| 下一步 | 统一观测与动作接口，接入 VR 和外骨骼遥操作。支持状态恢复、不同机器人本体的并行训练与评测。 |
| 长期愿景 | 玩家离线后，居民继续生活。记忆、社会关系、天气和物资流通共同影响他们的选择。 |

## 📦 资产与社区 <sub>Assets & Community</sub>

我们把开发经验整理成三套 Skill，涵盖[项目开发与验证](.agents/skills/robotlife-dev/SKILL.md)、[写实场景搭建](.agents/skills/afterlight/SKILL.md)和[数字人制作](.agents/skills/humanoit-character/SKILL.md)。后续将逐步开放制作工具、资产规范和仿真接口。

[Hugging Face · MirrorLife 3D 资产库](https://huggingface.co/datasets/umiskky/RobotLife-Assets) 已开放四个静态场景、25 件器物、88 组材质、五套原创机器人模型与六组动作。建筑模型保留住宅主体和庭院，开发用模型与实时游戏的细节有所区别。GitHub 公开可独立运行的仿真、动作和场景工具，完整 UE 工程未包含在本次源码中。

自研代码使用 [Apache-2.0](LICENSE)，再分发请保留适用的版权声明和 [NOTICE](NOTICE)。自研开发资产和示例 CSV 使用 [CC BY 4.0](https://huggingface.co/datasets/umiskky/RobotLife-Assets/blob/main/LICENSE.md)，可商用，请署名 **MirrorLife · Mosi-AI**、链接许可并说明修改。第三方素材、展示媒体、品牌和 Windows 试玩程序按各自条款使用。

**住宅是起点。** 从家到学校、医院和工厂，我们希望和大家一起，把这些地方连成社区，建成城市。

## 🌱 欢迎成为贡献者 <sub>Contributors</sub>

**如果家里有人在午睡，扫地机器人该先打扫哪间房？**

欢迎[给机器人出道题](https://github.com/Mosi-AI/MirrorLife/issues/new)。在 Issue 里写下一个生活场景，说说你希望机器人怎么做，怎样才算做得好。

也可以通过 [Pull Request](https://github.com/Mosi-AI/MirrorLife/pulls) 贡献 3D 模型、交互代码、测试用例或文档。第一次参与，可以从修正住宅导览里的一处标注开始。

感谢每一位为 MirrorLife 提出建议、参与测试和提交改动的朋友。 [查看贡献者 →](https://github.com/Mosi-AI/MirrorLife/graphs/contributors)
