<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="222" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>A home for people and robots</strong></p>

<p align="center">
  <a href="https://www.cvlab.site/mirrorlife/"><img width="30%" src="docs/media/nav/home-visit-en.svg" alt="Play online"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true"><img width="30%" src="docs/media/nav/home-windows-en.svg" alt="Windows"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img width="30%" src="docs/media/nav/home-build-en.svg" alt="3D assets"></a>
</p>

[![Qixue and the robots gather for a family portrait. Click to play the full film with English and Chinese subtitles.](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center">Click the still to watch the full film　05:17</p>

MirrorLife is a 3D home you can explore. Niangao comes running across the lawn. Amu sets out an extra cup. Stay for tea, or bring the kitchen into your own project and change how the robot reaches for the kettle.

### Come in for tea

Join the browser queue for a ten-minute visit. For offline play, download the 7.47 GB Windows ZIP. Allow 18 GB on a 64-bit Windows PC with DirectX 12 and Shader Model 6.

Extract the entire folder and launch `MirrorLife.exe`. Press `L` for English and `Enter` to start. Use `Shift + 3` to visit the kitchen, then `N` to take a sip when the tea is ready. Some characters look different in the film.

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

The [development guide](docs/development.en.md) covers motion editing, C++ examples, AI assistants and the status of the Unreal project. The four public scenes are static exports. Verification of the complete editable project is underway.

### What would you try?

Someone is napping. Where should the cleaning robot start? Suggest a household task in Issues or contribute a solution with a way to test it.

Our original code and assets are available for commercial use. Please credit **MirrorLife · Mosi-AI**.

Thank you to everyone who shared tools, models and recordings.

[Licenses and credits](docs/acknowledgements.md)　 [简体中文](README.md)
