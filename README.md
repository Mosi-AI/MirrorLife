<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="252" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>和机器人住进同一个家</strong></p>

<p align="center">
  <a href="https://www.cvlab.site/mirrorlife/"><img width="78" height="32" src="docs/media/nav/home-visit-zh.svg?v=93c5692" alt="在线试玩"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.2.1-Windows-x64.zip?download=true" title="Windows 64 位 · 8.05 GB · 下载 ZIP"><img width="78" height="32" src="docs/media/nav/home-windows-zh.svg?v=93c5692" alt="下载游戏"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img width="78" height="32" src="docs/media/nav/home-build-zh.svg?v=93c5692" alt="开发资产"></a>
</p>

[![栖雪、年糕和家里的机器人拍了一张全家福。点图观看中文正片《再挤一挤》。](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center">点击剧照观看《再挤一挤》　05:17</p>

MirrorLife 是一座可以走进去的 3D 别墅。年糕跑来接你，阿木在厨房多放了一只杯子。你可以等它沏好茶，也可以把厨房搬进自己的项目，改一改它伸手的动作。

### News

**2026 年 12 月 · 用代码复现 SeedWorld 演示**

从庭院蹦床到雨中送信，我们用 Blender 脚本搭建了前四段演示的场景、编排了动作，并在 Blender 里逐帧渲染，全程没有使用 AI 生成图像或视频。第五段《草地野餐》里，镜头掠过草莓甜点和柠檬水，转向草丛里的雏菊。

我们也会把复现这些场景用到的 **Skill** 同步发布到本仓库。

![从左到右，黄球在蹦床上弹跳，滑雪者腾空落地，机械臂接咖啡，小邮差冒雨送信，野餐布上摆着草莓甜点和柠檬水。](docs/media/preview/seedworld-demos.webp)

完整视频　[庭院蹦床](https://mosi-ai.github.io/MirrorLife/media/seedworld/trampoline.mp4) · [粉雪腾空](https://mosi-ai.github.io/MirrorLife/media/seedworld/powder-snow.mp4) · [机械臂接咖啡](https://mosi-ai.github.io/MirrorLife/media/seedworld/robot-coffee.mp4) · [雨中送信](https://mosi-ai.github.io/MirrorLife/media/seedworld/rainy-delivery.mp4) · [草地野餐](https://mosi-ai.github.io/MirrorLife/media/seedworld/meadow-picnic.mp4)

### 先去喝杯茶

浏览器排队入场，每次可玩 10 分钟。想离线玩，可[下载 Windows 0.2.1 Beta](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.2.1-Windows-x64.zip?download=true)（8.05 GB）。请预留 20 GB。需要 64 位 Windows、DirectX 12 和 Shader Model 6。

把 ZIP 完整解压到新文件夹，双击 `MirrorLife.exe`，选择「自由探索」并按 `Enter`。`Shift + 3` 直达厨房，留在原位，看到「茶泡好了」后按 `N` 喝一口。按住 `]` 把时间调到傍晚，按 `L` 恢复昼夜变化。

按 `Shift + 2` 去琴房找栖雪。她的面容、三层长发、黑框眼镜和衣着都来自《再挤一挤》R23 的钢琴镜头。按 `Enter` 接手钢琴，再按一次让她接着弹。

[操作说明](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md) · [实机截图](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/tree/main/playtest/v0.2.1) · [试玩条款](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/TERMS.txt) · [校验值](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/SHA256SUMS)

<details>
<summary>核对 Windows 压缩包</summary>

`MirrorLife-v0.2.1-Windows-x64.zip` · 8,046,425,656 字节

SHA-256 `a644dd3246c80c84e4e8a74068a0a4da4b387067a5118b54ee0cc62771a2b42d`

</details>

### 打开整座别墅

[UE 5.9 工程](Unreal/README.md)包含住宅、机器人和交互系统的 C++ 源码。克隆仓库，运行 `python tools/unreal.py` 下载六个配套资产包，共 7.03 GB。编译 `QilanEditor`，打开 `Unreal/Qilan.uproject`。初始关卡 `Entry` 是空的，按 **Play** 后才会载入别墅。

只想研究栖雪的演奏，可以单独[下载 UE 5.9 人物包](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true)。[角色说明](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)介绍了 26 个部件、演奏动作和各项素材的使用条款。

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

<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/media/site/wechat-20270105.png"><img src="docs/media/site/wechat-20270105.png" width="196" height="196" alt="MirrorLife 社区共建微信群二维码，点击查看大图"></a><br>
  <strong>MirrorLife 社区共建</strong><br>
  微信扫码进群 · 2027 年 1 月 5 日前有效
</p>

自研代码和资产可商用，使用时请注明 **MirrorLife · Mosi-AI**。

感谢每一位分享工具、模型和声音的作者。

[许可与致谢](docs/acknowledgements.md)　 [English](README.en.md)
