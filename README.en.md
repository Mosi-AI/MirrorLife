<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="252" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>A home for people and robots</strong></p>

<p align="center">
  <a href="https://www.cvlab.site/mirrorlife/"><img width="78" height="32" src="docs/media/nav/home-visit-en.svg?v=93c5692" alt="Play online"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.2.1-Windows-x64.zip?download=true" title="Windows x64 · 8.05 GB · Download ZIP"><img width="78" height="32" src="docs/media/nav/home-windows-en.svg?v=93c5692" alt="Windows"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img width="78" height="32" src="docs/media/nav/home-build-en.svg?v=93c5692" alt="3D assets"></a>
</p>

[![Qixue and the robots gather for a family portrait. Click to play the full film with English and Chinese subtitles.](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center">Click the still to watch the full film　05:17</p>

MirrorLife is a 3D home you can explore. Niangao comes running across the lawn. Amu sets out an extra cup. Stay for tea, or bring the kitchen into your own project and change how the robot reaches for the kettle.

### News

**December 2026 · Recreating SeedWorld demos with code**

We recreated the first four demos entirely in Blender. We scripted the scenes and animation, then rendered each frame without AI-generated images or video. In the fifth demo, Meadow Picnic, the camera moves past strawberry shortcake and lemonade toward a patch of daisies.

We'll also publish the **skills** we used to recreate these scenes in this repository.

![A ball bounces on a trampoline, a skier lands a jump, a robot arm fills a cup of coffee, a courier delivers a letter in the rain, and the camera pans across a picnic blanket.](docs/media/preview/seedworld-demos.webp)

Full videos　[Courtyard trampoline](https://mosi-ai.github.io/MirrorLife/media/seedworld/trampoline.mp4) · [Powder snow](https://mosi-ai.github.io/MirrorLife/media/seedworld/powder-snow.mp4) · [Robot barista](https://mosi-ai.github.io/MirrorLife/media/seedworld/robot-coffee.mp4) · [Rainy delivery](https://mosi-ai.github.io/MirrorLife/media/seedworld/rainy-delivery.mp4) · [Meadow picnic](https://mosi-ai.github.io/MirrorLife/media/seedworld/meadow-picnic.mp4)

### Come in for tea

Join the queue for a ten-minute visit in your browser. To play offline, [download Windows 0.2.1 Beta](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.2.1-Windows-x64.zip?download=true) (8.05 GB). Allow 20 GB of free space on a 64-bit Windows PC with DirectX 12 and Shader Model 6.

Extract the ZIP into a new folder and open `MirrorLife.exe`. If the main menu is in Chinese, press `L` to switch to English. Select **Explore the villa** and press `Enter`. Press `Shift + 3` to visit the kitchen. Stay by the stove and press `N` when you see “Tea is ready”. Hold `]` to watch the sun set. Press `L` to resume the day cycle.

Press `Shift + 2` to visit Qixue at the piano. Her face, three layers of hair, glasses and outfit come from the film’s R23 piano scenes. Press `Enter` to play, then press it again to let her continue.

[Controls](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.en.md) · [Screenshots](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/tree/main/playtest/v0.2.1) · [Terms](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/TERMS.txt) · [SHA-256](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/SHA256SUMS)

<details>
<summary>Verify the Windows ZIP</summary>

`MirrorLife-v0.2.1-Windows-x64.zip` · 8,046,425,656 bytes

SHA-256 `a644dd3246c80c84e4e8a74068a0a4da4b387067a5118b54ee0cc62771a2b42d`

</details>

### Open the whole home

The [UE 5.9 project](Unreal/README.en.md) includes C++ for the home, robots and interactions. Clone this repository and run `python tools/unreal.py` to install the six matching asset packs (7.03 GB). Build `QilanEditor` and open `Unreal/Qilan.uproject`. The `Entry` map opens empty. Press **Play** to load the villa.

To work on Qixue alone, [download her UE 5.9 character pack](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true). The [character guide](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md) covers the 26 components, animation and terms for each source.

For a first change, move a rooftop fork one centimeter and check that its collision moves with it. The [engine map](docs/engine-map.md) includes a task you can hand to a coding assistant.

<a id="quick-start"></a>

### Replay Amu’s reach

From the repository root, run these two commands with Python 3.10 or newer. They use the standard library and download about 106 MiB.

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen-tea.glb
```

Import `kitchen-tea.glb` into Blender. Pause at **4.1 seconds** and look at the gap between the left fingertips and the handle. Only the robot moves in this example. The kettle stays still.

![Amu places the kettle on the hob in the interactive villa.](docs/media/preview/kitchen-motion.webp)

*Footage from the villa. The development example uses a different robot design.*

To edit a motion yourself, see the [standalone examples](docs/development.en.md).

### What would you try?

Someone is napping. Where should the cleaning robot start? Suggest a household task in [Issues](https://github.com/Mosi-AI/MirrorLife/issues) or contribute a solution with a way to test it.

<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/media/site/wechat-20270105.png"><img src="docs/media/site/wechat-20270105.png" width="196" height="196" alt="MirrorLife WeChat group QR code. Click to enlarge."></a><br>
  <strong>MirrorLife on WeChat</strong><br>
  Scan to join before January 5, 2027
</p>

Our original code and assets are available for commercial use. Please credit **MirrorLife · Mosi-AI**.

Thank you to everyone who shared tools, models and recordings.

[Licenses and credits](docs/acknowledgements.md)　 [简体中文](README.md)
