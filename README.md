<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/"><picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="290" alt="MirrorLife">
  </picture></a>
</p>

<p align="center"><strong>和机器人住进同一个家</strong>　<a href="README.en.md" lang="en">English</a></p>

<p align="center">
  <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true"><img src="docs/media/nav/playtest-zh.svg" alt="免费下载 Windows 试玩版 / 7.47 GB" width="32%"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img src="docs/media/nav/library-zh.svg" alt="浏览 3D 资产 / Hugging Face" width="32%"></a> <a href="https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip"><img src="docs/media/nav/toolkit-zh.svg" alt="下载独立开发包 / Python + C++17" width="32%"></a>
</p>

[![年糕跑过草坪，跟它进屋拍一张全家福。点击观看《再挤一挤》4K 预告。](docs/media/preview/residence.webp)](https://mosi-ai.github.io/MirrorLife/media/residence.mp4)

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/media/residence.mp4">4K 预告</a> · <a href="https://mosi-ai.github.io/MirrorLife/house/">住宅导览</a> · <a href="https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1">试玩说明</a> · <a href="#quick-start">运行示例</a></p>

## 跟年糕进屋

在厨房，阿木正伸手去提铜壶。你可以等它泡好茶，坐到栖雪身旁接着弹完一段旋律，或乘五站电梯下到地下二层，和机器人对打一局。

[免费下载 Windows 测试版 · 7.47 GB](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true)。解压整个 ZIP，双击 `MirrorLife.exe`，按 `Enter` 从庭院出发。`WASD` 走动，拖动鼠标环顾，`Esc` 打开 21 处地点的导览，`H` 查看操作。

<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/media/site/meadow.mp4"><img src="docs/media/site/dog.webp" alt="年糕在草坪上跑" width="32%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/site/kettle.mp4"><img src="docs/media/site/robot.webp" alt="阿木提起铜壶" width="32%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/site/rally.mp4"><img src="docs/media/site/play.webp" alt="来来和回回隔网对打" width="32%"></a>
</p>

| 拜访 | 到达后可以做什么 |
| --- | --- |
| `Shift + 1`　年糕 | 跟拍机器狗穿过花园。按 `R` 重新跟上 |
| `Shift + 2`　栖雪 | 按 `Enter` 接手钢琴，再按一次交还 |
| `Shift + 3`　阿木 | 等茶沏好后按 `N` 喝一口。喝完一杯，看看它怎样续泡 |
| `Shift + 4`　芝麻 | 用 `N` 控制巡扫和回充，`Shift + N` 恢复自动清扫 |
| `Shift + 5`　小满 | 用 `N` 接管无人机，`Q` 下降，`E` 上升 |
| `Shift + 6`　来来和回回 | 按 `N` 上场，`J` 发球，方向键控制回击，`Y` 离场 |

<details>
<summary><strong>查看 Windows 实机画面与运行要求</strong></summary>

Windows x64，DirectX 12 与 Shader Model 6。建议预留 18 GB，使用独立显卡与 SSD。游戏离线运行，运行库随包提供。请保留和 `MirrorLife.exe` 同级的 `Engine` 与 `Qilan` 目录。测试程序未签名，最低配置待测。

<p align="center"><a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md"><img src="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/overlook.png" alt="秋日下午的住宅与庭院 · Windows 实机" width="49%"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md"><img src="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/tea.png" alt="厨房里刚沏好的茶 · Windows 实机" width="49%"></a></p>

[![别墅主菜单和花树庭院](docs/media/windows-villa.png)](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)

[![玩家视角下的乒乓球赛](docs/media/windows-rally.png)](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)

[图文操作指南](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)　 [版本说明与 SHA-256](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1)　 [试玩条款](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/TERMS.txt)

</details>

<a id="quick-start"></a>

## 在自己的项目里重现这一幕

[开发资产](https://huggingface.co/datasets/umiskky/MirrorLife-Assets)包含四个静态场景、25 件器物、88 组 PBR 材质、五套原创机器人外形和六组仿真动作。只想看模型，可以先打开[带贴图的球室 GLB，20.7 MB](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/table_tennis.glb?download=true)。

### 让阿木在厨房里动起来

只需要开发示例，可[单独下载 SDK · 148 KB](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip)。

安装 Python 3.10 或更新版本，在解压后的 SDK 根目录或 GitHub 仓库根目录运行以下命令。示例只使用标准库，约需下载 106 MiB。把生成的 `kitchen.glb` 导入 Blender，切到场景相机并播放时间轴，就能看到阿木在灶台前伸手握壶。

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen.glb
```

用 `python tools/download_assets.py --list` 查看各组的下载大小。下载器逐项检查 SHA-256，保留已修改的本地文件。`--pack all` 获取全部开发数据，跳过 Windows 试玩包。

下方各示例的资产路径以你的下载位置为准。沿用上面的命令，在仓库根目录用 `assets/`，进入 `build/` 后用 `../assets/`。再次生成厨房场景时，请换一个输出文件名。

只读球室 GLB 用 `--pack table_tennis`。要用 `tools/scene/check_assets.py` 完整校验球室，同时下载 `--pack materials --pack objects`，或直接选 `--pack all`。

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

### 离线浏览展示站

下载完整 GitHub 仓库后，打开 `docs/index.html` 进入展示站，或打开 `docs/house/index.html` 查看[住宅导览](#tour)。选择房间编号，按左右方向键切换，点击画面放大。展示站、导览和[动图预览](docs/media/preview/)可离线查看。

**住宅短片**　[四季与昼夜 · 20 秒](docs/media/seasons-day.mp4) · [《再挤一挤》预告](docs/media/residence.mp4) · [交互演示](docs/media/simulation.mp4)

**机器人演示**　[草坪上的四足机器人](docs/media/site/meadow.mp4) · [放壶与点火](docs/media/site/kettle.mp4) · [乒乓球对打](docs/media/site/rally.mp4)

## 从春晨到冬夜

住宅和庭院占地约 **1,687 ㎡**，地上、地下各两层，五站电梯直达屋顶露台。[打开在线住宅导览](https://mosi-ai.github.io/MirrorLife/house/)，同一扇窗从清晨看到入夜。

[![春晨到冬夜，观看 20 秒短片](docs/media/preview/seasons-day.webp)](https://mosi-ai.github.io/MirrorLife/media/seasons-day.mp4)

<a id="tour" name="tour"></a>

<details>
<summary><strong>住宅导览</strong> · 6 个区域，68 个视角</summary>

[![同一机位拍下春日清晨、夏日正午、秋日傍晚和亮灯后的冬夜](docs/media/preview/seasons-grid.webp)](docs/media/seasons-grid.webp)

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

## 停电之后，烧一壶水要多等多久？

据团队估算，住宅原型中约 **80%** 的环境对象可交互。提壶、接水、加热，这几个动作既能用来泡茶，也能用来准备早餐。

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/kitchen-motion.webp"><img src="docs/media/preview/kitchen-motion.webp" width="100%" alt="机器人把铜壶放上灶台 · 4K 动图"></a></td>
    <td width="50%" align="center"><a href="docs/media/utility-motion.webp"><img src="docs/media/preview/utility-motion.webp" width="100%" alt="水电气总控 · 4K 动图"></a></td>
  </tr>
</table>

模拟停电时，地下的增压泵停转，进水流量从每分钟 **7.32 升** 降到 **4.64 升**。按这个流量估算，每接一升水，机器人要多等约 **4.7 秒**。



同一杯咖啡，横移 **6.4 厘米**。在住宅仿真中，慢慢移动一滴没洒，快速移动却洒出约 **24 毫升**。

我们希望玩家能用动作捕捉和力反馈手套示范如何稳住手腕。研究者可以回到拿起杯子的那一刻，换一套控制策略，比较耗时和洒出的水量。

## 同一个世界的运行方式

住宅原型由 **UE5 和 C++** 驱动，通过 Pixel Streaming 2 和 WebRTC 支持浏览器实时交互。我们的目标是让游戏与机器人训练共享世界状态和物理规则。

<details>
<summary>查看五层架构图</summary>

[![查看五层架构图 · 用户交互、智能体决策、感知与控制、物理仿真、世界状态](docs/media/world-architecture.svg)](docs/media/world-architecture.svg)

</details>

<details>
<summary>从练球计划到回球落点</summary>

我们计划为每位居民提供独立的 Agent Harness。大语言模型结合长期记忆安排练习。球一发出，视觉语言动作模型（VLA）和控制策略根据图像、触觉与关节状态调整步伐和拍面。物理引擎算出的落点，既是玩家看到的结果，也是机器人调整下一拍的依据。

我们计划用 OpenUSD 描述资产、空间关系和物理属性，用 Newton 与 NVIDIA Warp 加速动力学计算和并行仿真。每个自由度由一个求解器更新。

</details>

**昨天，你靠一记下旋球赢了机器人。几天后再上线，这一招还管用吗？** 今天的试玩版已经能让你上场。我们希望将来你离开之后，机器人也能复盘落点，约栖雪去地下球房练习。

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/media/site/rally.mp4"><img src="docs/media/preview/rally-motion.webp" alt="机器人对打" width="49%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/piano-motion.webp"><img src="docs/media/preview/piano-motion.webp" alt="琴房演奏" width="49%"></a></p>

## 发展路线 <sub>Roadmap</sub>

| 阶段 | 进展与目标 |
| --- | --- |
| 已完成 | 完整别墅 Windows 试玩版、浏览器实时交互、68 个视角的导览、独立 SDK 与首批开发资产。 |
| 开发中 | 改进物体接触、液体和织物仿真，验证角色动作和力反馈手套设计。 |
| 下一步 | 统一观测与动作接口，接入 VR 和外骨骼遥操作。支持状态恢复、不同机器人本体的并行训练与评测。 |
| 长期愿景 | 玩家离线后，居民继续生活。记忆、社会关系、天气和物资流通共同影响他们的选择。 |

## 资产与社区 <sub>Assets & Community</sub>

我们把开发经验整理成三套 Skill，涵盖[项目开发与验证](.agents/skills/robotlife-dev/SKILL.md)、[写实场景搭建](.agents/skills/afterlight/SKILL.md)和[数字人制作](.agents/skills/humanoit-character/SKILL.md)。后续将逐步开放制作工具、资产规范和仿真接口。

[Hugging Face · MirrorLife 3D 资产库](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) 已开放四个静态场景、25 件器物、88 组材质、五套原创机器人模型与六组动作。建筑模型保留住宅主体和庭院，开发用模型与实时游戏的细节有所区别。GitHub 公开可独立运行的仿真、动作和场景工具，完整 UE 工程未包含在本次源码中。

自研代码使用 [Apache-2.0](LICENSE)，再分发请保留适用的版权声明和 [NOTICE](NOTICE)。自研开发资产和示例 CSV 使用 [CC BY 4.0](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md)，可商用，请署名 **MirrorLife · Mosi-AI**、链接许可并说明修改。第三方素材、展示媒体、品牌和 Windows 试玩程序按各自条款使用。

**住宅是起点。** 从家到学校、医院和工厂，我们希望和大家一起，把这些地方连成社区，建成城市。

## 欢迎成为贡献者 <sub>Contributors</sub>

**如果家里有人在午睡，扫地机器人该先打扫哪间房？**

欢迎[给机器人出道题](https://github.com/Mosi-AI/MirrorLife/issues/new)。在 Issue 里写下一个生活场景，说说你希望机器人怎么做，怎样才算做得好。

也可以通过 [Pull Request](https://github.com/Mosi-AI/MirrorLife/pulls) 贡献 3D 模型、交互代码、测试用例或文档。第一次参与，可以从修正住宅导览里的一处标注开始。

感谢每一位为 MirrorLife 提出建议、参与测试和提交改动的朋友。 [查看贡献者 →](https://github.com/Mosi-AI/MirrorLife/graphs/contributors)

## 致谢

感谢 Avetis Zakharyan 和 [Humanoit](https://github.com/azakhary/humanoit) 社区公开角色制作工具和 [Skills](https://github.com/azakhary/humanoit/tree/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills)，也感谢 Thomas Ricouard 分享 [Afterlight 的制作过程](https://developers.openai.com/blog/building-afterlight-with-astra)。

从用 [Blender](https://www.blender.org/) 渲染的住宅，到 [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) 场景、[Godot XR Tools](https://github.com/GodotVR/godot-xr-tools) 的持拍手和 [Salamander](https://github.com/sfzinstruments/SalamanderGrandPiano) 的钢琴采样，许多作者的工作都留在了这座家里。[查看完整致谢、原项目与许可](docs/acknowledgements.md)
