<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/"><picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="250" alt="MirrorLife">
  </picture></a>
</p>

<p align="center"><strong>A home for people and robots</strong> · <a href="README.md" lang="zh-CN">简体中文</a></p>

<p align="center"><strong><a href="https://www.cvlab.site/mirrorlife/">Play online</a> · <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true">Windows ZIP</a> · <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets">3D assets</a> · <a href="#quick-start">Start coding</a></strong></p>

[![The residents pose for a family photo. Watch A Little Closer with English and Chinese subtitles.](docs/media/site/family.webp)](https://mosi-ai.github.io/MirrorLife/)

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/">Watch the film · 05:17</a>　·　<a href="https://mosi-ai.github.io/MirrorLife/house/">Tour 68 views</a>　·　<a href="docs/inside.en.md">How the simulation works</a></p>

MirrorLife is an interactive home built with Unreal Engine 5 and C++. Follow Niangao across the lawn to find Amu making tea. Stay for a cup, or take the kitchen and motion data into your own project and see how close the robot’s fingers get to the handle.

## Visit the house

[Play in a browser](https://www.cvlab.site/mirrorlife/) without installing anything or entering a token. Join the queue for a ten-minute visit. The [offline Windows build](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md) lets you explore the entire villa, jump to 21 locations and meet six groups of residents. The film is a staged performance. The cast and interactions differ in Beta 1.

| Windows shortcuts | What to try |
| --- | --- |
| `Shift + 1` follows Niangao outside | `Shift + 2` takes you to the piano. Press `Enter` to play |
| `Shift + 3` takes you to the kitchen. Press `N` to sip tea | `Shift + 4` finds Zhima. Press `N` to change its cleaning state |
| `Shift + 5` takes you to the roof. Press `N` to fly | `Shift + 6` takes you to the table. Press `N` to join and `J` to serve |

Windows x64 · DirectX 12 · Shader Model 6 · 7.47 GB ZIP · 18 GB free space. Extract the entire folder. Launch `MirrorLife.exe`, press `L` in the menu for English and `Enter` to start. Move with `WASD`, drag to look around, press `H` for help and `Esc` to leave an activity or open the guide. [Release notes and checksums](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1)

<a id="quick-start"></a>

## Bring Amu into your kitchen

Use Python 3.10+ with the standard library. Run these commands from the root of this repository or the extracted [standalone SDK](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip). They download about 106 MiB. For AI-assisted development, clone the repository and read [AGENTS.md](AGENTS.md) and the [project skills](.agents/skills/).

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen-tea.glb
```

Import `kitchen-tea.glb` into Blender, switch to the scene camera and **pause at 4.1 seconds**. Look at Amu’s left fingertips and the kettle handle. This example places a prebuilt animation in a static room. The kettle and water stay still. [Edit a pose and place your new animation back in the room →](examples/residents/)

[![Watch Amu making tea in the interactive villa](docs/media/preview/kitchen-motion.webp)](https://mosi-ai.github.io/MirrorLife/media/site/kettle.mp4)

*Footage from the villa. The development example uses a different robot design. [Download the animated model](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/previews/residents/tea.glb?download=true).*

## Start with a question

| Question | Example |
| --- | --- |
| Where did the ball land on the table? | [Map observations into scene coordinates](examples/load_scene/) |
| Will the ball clear the net if I change the paddle angle by 2°? | [Run a C++17 simulation](examples/simulate_ball/) |
| Can I reproduce six returns from 43 observations? | [Compare trajectories and residuals](examples/replay_rally/) |
| Are the dimensions and texture bindings correct? | [Check a GLB or convert to OpenUSD](tools/scene/) |

<details>
<summary><strong>Build the C++ examples and run the tests</strong> · CMake 3.16+ and a C++17 compiler</summary>

```bash
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

All five tests run offline. Visual Studio puts executables in `build/Release/`. Single-configuration generators typically use `build/`.
</details>

## What you can download

- [Development assets v0.1.1](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) include four static scenes, 25 objects, 88 PBR materials, five robot designs and six simulated motion clips. Inspect the packs with `python tools/download_assets.py --list`. The downloader verifies SHA-256 hashes.
- [Windows Beta 1](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md) contains the playable villa. The film, the game and the exchange models use different character assets. The full editable Unreal project is not yet available.
- [Inside the villa](docs/inside.en.md) covers physics experiments and the roadmap. The [house tour](docs/house/index.html) works locally. The full film and the live demo require an internet connection.

## Contribute a household task

**Where should the cleaning robot start when someone is napping?** [Describe a task](https://github.com/Mosi-AI/MirrorLife/issues/new) with a location, an action and a way to tell whether it worked. [Pull requests](https://github.com/Mosi-AI/MirrorLife/pulls) with steps to reproduce and test results are welcome.

Original code is licensed under [Apache-2.0](LICENSE). Keep applicable copyright notices and [NOTICE](NOTICE) when redistributing. Original development assets and sample CSVs use [CC BY 4.0](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md). Commercial use is welcome with credit to **MirrorLife · Mosi-AI**, a license link and a note about changes. Third-party materials, branding, showcase media and the [game](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/TERMS.txt) have separate terms.

## Acknowledgements

Thank you to Avetis Zakharyan and the [Humanoit](https://github.com/azakhary/humanoit) community for their character tools and [skills](https://github.com/azakhary/humanoit/tree/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills), and to Thomas Ricouard for sharing [how he built Afterlight](https://developers.openai.com/blog/building-afterlight-with-astra).

The work of many people lives in this house, from the home rendered in [Blender](https://www.blender.org/) and scenes shared through [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) to the paddle hand from [Godot XR Tools](https://github.com/GodotVR/godot-xr-tools) and the [Salamander](https://github.com/sfzinstruments/SalamanderGrandPiano) piano samples. [Full credits, projects and licenses](docs/acknowledgements.md)
