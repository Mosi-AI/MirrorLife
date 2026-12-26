<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="252" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>A home for people and robots</strong></p>

<p align="center">
  <a href="https://www.cvlab.site/mirrorlife/"><img width="78" height="32" src="docs/media/nav/home-visit-en.svg?v=93c5692" alt="Play online"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.en.md" title="Windows x64 · 6.87 GB · Download and controls"><img width="78" height="32" src="docs/media/nav/home-windows-en.svg?v=93c5692" alt="Windows"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img width="78" height="32" src="docs/media/nav/home-build-en.svg?v=93c5692" alt="3D assets"></a>
</p>

[![Qixue and the robots gather for a family portrait. Click to play the full film with English and Chinese subtitles.](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center">Click the still to watch the full film　05:17</p>

MirrorLife is a 3D home you can explore. Niangao comes running across the lawn. Amu sets out an extra cup. Stay for tea, or bring the kitchen into your own project and change how the robot reaches for the kettle.

### Come in for tea

Join the queue for a ten-minute visit in your browser. To play offline, download the 6.87 GB Windows 0.2.0 Beta ZIP. Allow 16 GB of free space on a 64-bit Windows PC with DirectX 12 and Shader Model 6.

Extract the ZIP into a new folder and open `MirrorLife.exe`. If the main menu is in Chinese, press `L` to switch to English. Select **Explore the villa** and press `Enter`. Press `Shift + 3` to visit the kitchen. Stay by the stove and press `N` when you see “Tea is ready”. Hold `]` to watch the sun set. Press `L` to resume the day cycle. Qixue’s in-game appearance differs from the film.

### Open the whole home

The [UE 5.9 project](Unreal/README.en.md) includes C++ for the home, robots and interactions. Clone this repository and run `python tools/unreal.py` to install 6.26 GB of matching assets. Build `QilanEditor` and open `Unreal/Qilan.uproject`. The `Entry` map opens empty. Press **Play** to load the villa.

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

Our original code and assets are available for commercial use. Please credit **MirrorLife · Mosi-AI**.

Thank you to everyone who shared tools, models and recordings.

[Licenses and credits](docs/acknowledgements.md)　 [简体中文](README.md)
