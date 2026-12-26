<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="252" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>和机器人住进同一个家</strong></p>

<p align="center">
  <a href="https://www.cvlab.site/mirrorlife/"><img width="78" height="32" src="docs/media/nav/home-visit-zh.svg?v=93c5692" alt="在线试玩"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md" title="Windows 64 位 · 6.87 GB · 下载与操作说明"><img width="78" height="32" src="docs/media/nav/home-windows-zh.svg?v=93c5692" alt="下载游戏"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img width="78" height="32" src="docs/media/nav/home-build-zh.svg?v=93c5692" alt="开发资产"></a>
</p>

[![栖雪、年糕和家里的机器人拍了一张全家福。点图观看中文正片《再挤一挤》。](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center">点击剧照观看《再挤一挤》　05:17</p>

MirrorLife 是一座可以走进去的 3D 别墅。年糕跑来接你，阿木在厨房多放了一只杯子。你可以等它沏好茶，也可以把厨房搬进自己的项目，改一改它伸手的动作。

### 先去喝杯茶

浏览器排队入场，每次可玩 10 分钟。想离线玩，下载 Windows 0.2.0 Beta（6.87 GB），请预留 16 GB。需要 64 位 Windows、DirectX 12 和 Shader Model 6。

把 ZIP 完整解压到新文件夹，双击 `MirrorLife.exe`，选择「自由探索」并按 `Enter`。`Shift + 3` 直达厨房，留在原位，看到「茶泡好了」后按 `N` 喝一口。按住 `]` 把时间调到傍晚，按 `L` 恢复昼夜变化。游戏里栖雪的造型与影片不同。

### 打开整座别墅

[UE 5.9 工程](Unreal/README.md)包含住宅、机器人和交互系统的 C++ 源码。克隆仓库，运行 `python tools/unreal.py` 下载 6.26 GB 配套资产。编译 `QilanEditor`，打开 `Unreal/Qilan.uproject`。初始关卡 `Entry` 是空的，按 **Play** 后才会载入别墅。

第一次改场景，可以试试把天台餐叉挪动一厘米，看看碰撞有没有跟着走。[工程地图](docs/engine-map.md)里有可以直接交给 AI 助手的任务。

<a id="quick-start"></a>

### 让阿木在你的电脑上动起来

在仓库根目录用 Python 3.10 或更高版本运行两条命令。只用标准库，首次下载约 106 MiB。

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen-tea.glb
```

用 Blender 打开 `kitchen-tea.glb`，停在 **4.1 秒**。看看左手指尖与壶柄之间还有多少距离。这个示例只回放机器人的动作，水壶保持静止。

![住宅实机里，阿木把壶放上炉灶。开发示例使用独立设计的机器人外形。](docs/media/preview/kitchen-motion.webp)

*住宅实机片段。示例中的机器人采用开发版外形。*

想自己改一段动作，见[轻量开发指南](docs/development.md)。

### 一起来做

家里有人午睡，扫地机器人该先打扫哪里？欢迎在 [Issues](https://github.com/Mosi-AI/MirrorLife/issues) 留下一道生活题，或提交你的解法。

自研代码和资产可商用，使用时请注明 **MirrorLife · Mosi-AI**。

感谢每一位分享工具、模型和声音的作者。

[许可与致谢](docs/acknowledgements.md)　 [English](README.en.md)
