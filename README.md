<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/"><picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="250" alt="MirrorLife">
  </picture></a>
</p>

<p align="center"><strong>和机器人住进同一个家</strong> · <a href="README.en.md" lang="en">English</a></p>

<p align="center"><strong><a href="https://www.cvlab.site/mirrorlife/">在线试玩</a> · <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true">Windows 下载</a> · <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets">3D 资产</a> · <a href="#quick-start">动手开发</a></strong></p>

[![栖雪和六位机器人在家里拍全家福，点击观看《再挤一挤》中文正片](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/">《再挤一挤》中文正片 · 05:17</a>　·　<a href="https://mosi-ai.github.io/MirrorLife/house/">68 个住宅视角</a>　·　<a href="docs/inside.md">模拟一杯水和一场球</a></p>

MirrorLife 是一座用 UE5 和 C++ 搭建的可交互住宅。跟着年糕穿过庭院，你会遇到在灶台前泡茶的阿木。你可以喝一口茶，也可以把同一间厨房和机器人的动作带回自己的项目，看看它的指尖离壶柄还有多远。

## 先去家里走走

[浏览器试玩](https://www.cvlab.site/mirrorlife/)无需安装或填写口令。加入排队，轮到你时可以逛 10 分钟。[Windows 离线版](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)可以自由走遍别墅，还有 21 处地点和 6 组居民互动。正片是剧情演出，Beta 1 的人物造型和玩法以实机为准。

| Windows 初访路线 | 到了以后 |
| --- | --- |
| `Shift + 1` 跟年糕跑过草坪 | `Shift + 2` 去琴房，按 `Enter` 接手钢琴 |
| `Shift + 3` 去厨房，按 `N` 喝茶 | `Shift + 4` 看芝麻巡扫，按 `N` 切换状态 |
| `Shift + 5` 上屋顶，按 `N` 驾驶无人机 | `Shift + 6` 去球室，按 `N` 上场、`J` 发球 |

Windows x64 · DX12 · Shader Model 6 · 7.47 GB 下载 · 预留 18 GB。完整解压，双击 `MirrorLife.exe`，按 `Enter` 入场。`WASD` 移动，拖动鼠标环顾，`H` 看按键，`Esc` 退出接管或打开导览。[版本与 SHA-256](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1)

<a id="quick-start"></a>

## 让阿木在你的厨房里动起来

用 Python 3.10+ 标准库，从 [SDK 压缩包](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip) 或仓库根目录运行。第一次下载约 106 MiB。使用 AI 助手请克隆仓库，先读 [AGENTS.md](AGENTS.md) 和 [Skills](.agents/skills/)。

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen-tea.glb
```

用 Blender 导入 `kitchen-tea.glb`，切到场景相机。**停在 4.1 秒**，检查阿木左手的指尖和壶柄。示例把预先生成的机器人动画放进静态厨房，茶壶和水保持不动。[跟着教程改一帧动作，再把它放回厨房 →](examples/residents/)

[![阿木在灶台边准备茶水，点击观看住宅中的完整互动](docs/media/preview/kitchen-motion.webp)](https://mosi-ai.github.io/MirrorLife/media/site/kettle.mp4)

*住宅实机片段。开发示例采用独立设计的机器人外形。[查看可下载的动画模型](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/previews/residents/tea.glb?download=true)*

## 选一个可以测试的问题

| 你想知道什么 | 从这里开始 |
| --- | --- |
| 球落在了球桌的哪里？ | [把观测点转换成场景坐标](examples/load_scene/) |
| 拍面多转 2°，球还能过网吗？ | [运行 C++17 球路仿真](examples/simulate_ball/) |
| 能从 43 个观测复验 6 次回球吗？ | [对比仿真轨迹和误差](examples/replay_rally/) |
| 怎么检查一件物品的尺寸与贴图？ | [读取 GLB，转换 OpenUSD](tools/scene/) |

<details>
<summary><strong>编译并测试 C++ 示例</strong> · CMake 3.16+ 和 C++17 编译器</summary>

```bash
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

这 5 个测试可以离线运行。Windows 的 Visual Studio 构建会把程序放在 `build/Release/`，单配置生成器一般放在 `build/`。
</details>

## 现在能下载什么

- [开发资产 v0.1.1](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) 有四个静态场景、25 件物品、88 组 PBR 材质、5 套开发版机器人和 6 组仿真动作。`python tools/download_assets.py --list` 查看分组。下载器核对每个文件的 SHA-256。
- [试玩版 Beta 1](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md) 包含可漫游的完整别墅。游戏、影片和开发模型的角色外观有差异。完整可编辑的 UE5 工程尚未发布。
- [场景实验和开发计划](docs/inside.md) 记录住宅中的水、电、运动和光照。[住宅导览](docs/house/index.html) 可在本地打开，完整正片和在线试玩需要联网。

## 一起把家里的一件事做好

**有人在午睡，扫地机器人该先去哪里？** [给居民出道题](https://github.com/Mosi-AI/MirrorLife/issues/new)，写下事情发生在哪里、希望机器人做什么、怎样算成功。也欢迎提交带复现步骤和测试结果的 [Pull Request](https://github.com/Mosi-AI/MirrorLife/pulls)。

自研代码按 [Apache-2.0](LICENSE) 发布，再分发时请保留适用的版权声明和 [NOTICE](NOTICE)。自研开发资产和示例 CSV 采用 [CC BY 4.0](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md)，允许商用。请署名 **MirrorLife · Mosi-AI**、链接许可并注明改动。第三方素材、品牌、展示媒体与[游戏](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/TERMS.txt)各有条款。

## 致谢

感谢 Avetis Zakharyan 和 [Humanoit](https://github.com/azakhary/humanoit) 社区公开角色制作工具和 [Skills](https://github.com/azakhary/humanoit/tree/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills)，也感谢 Thomas Ricouard 分享 [Afterlight 的制作过程](https://developers.openai.com/blog/building-afterlight-with-astra)。

从用 [Blender](https://www.blender.org/) 渲染的住宅，到 [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) 场景、[Godot XR Tools](https://github.com/GodotVR/godot-xr-tools) 的持拍手和 [Salamander](https://github.com/sfzinstruments/SalamanderGrandPiano) 的钢琴采样，许多作者的工作都留在了这座家里。[查看完整致谢、原项目与许可](docs/acknowledgements.md)
