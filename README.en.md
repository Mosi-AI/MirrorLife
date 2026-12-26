<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="345" alt="MirrorLife">
  </picture>
</p>

<p align="center"><strong>A Living World for Humans and Robots.</strong></p>
<p align="center"><a href="README.md" lang="zh-CN">简体中文</a> · <strong>English</strong></p>

<p align="center"><a href="https://huggingface.co/datasets/umiskky/RobotLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true"><strong>Free Windows playtest · 7.47 GB</strong></a> · <a href="https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1">Setup & controls</a> · <a href="https://huggingface.co/datasets/umiskky/RobotLife-Assets">3D assets</a> · <a href="#quick-start">Run the examples</a> · <a href="NOTICE">Credits and licenses</a></p>

<p align="center">
  <a href="docs/media/residence.mp4"><img src="https://github.com/user-attachments/assets/1641b128-d9b2-4e92-aca4-876dbbdac9ad" width="23%" height="68" alt="Trailer"></a>
  <a href="#tour"><img src="https://github.com/user-attachments/assets/86ead5c5-2acc-4ecd-a8d0-4f7dbe4b8d28" width="23%" height="68" alt="House tour"></a>
  <a href="docs/media/seasons-day.mp4"><img src="https://github.com/user-attachments/assets/3aee1a6c-7e13-456e-8239-45bd14d70079" width="23%" height="68" alt="Seasons"></a>
  <a href="docs/media/simulation.mp4"><img src="https://github.com/user-attachments/assets/005ee16d-af38-487c-9c7a-58468e3d7683" width="23%" height="68" alt="Interactions"></a>
</p>

**Yesterday, you beat your robot with a backspin serve. When you log back in a few days later, will it still work?**

We’re building MirrorLife, a persistent world where people can take part, robots can learn from experience, and digital residents can make plans of their own.

Our first world is a home. We want players to make breakfast with a robot and researchers to run that same morning a thousand times.

[![A Little Closer trailer. Follow the robot dog inside for a family portrait with Qixue and the robots.](https://github.com/user-attachments/assets/b06d9c8f-94a2-4370-a088-a5955b1e2755)](docs/media/residence.mp4)

<p align="center"><sub><a href="docs/media/residence.mp4">A Little Closer · Watch the trailer in 4K</a></sub></p>

## ✨ Key Features

### 🖐️ Interactive World

We estimate that **80%** of the objects in the residential prototype are interactive. Picking up a kettle, filling it, and heating the water are actions a robot can combine to make tea or prepare breakfast.

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/kitchen-motion.webp"><img src="https://github.com/user-attachments/assets/dc73de50-6d4e-4c8f-87db-8784357aa076" width="100%" alt="Setting the kettle on the stove · 4K"></a></td>
    <td width="50%" align="center"><a href="docs/media/utility-motion.webp"><img src="https://github.com/user-attachments/assets/7ccd0f7d-5968-476a-a7bf-b510cf7d5012" width="100%" alt="Water, power and gas controls · 4K"></a></td>
  </tr>
</table>

During a simulated power outage, the basement booster pump stopped. Water flow dropped from **7.32 to 4.64 litres per minute**. The robot had to wait longer to fill the same kettle.

### ⚛️ Physics-Based Simulation

Could you return that backspin serve by opening the paddle face two more degrees? We want a player to try one swing in VR and a researcher to test thousands of swings in parallel on a GPU.

<p align="center">
  <a href="docs/media/site/rally.mp4"><img src="https://github.com/user-attachments/assets/084ce812-99f4-41f9-b05e-05fcd8c614e0" width="760" alt="Two robots playing table tennis · Watch in 4K"></a>
</p>

### 🤖 Embodied Agents

Imagine your robot reviewing yesterday’s match after you log off. It asks Qixue to help it practise returning backspin. She agrees, once she’s finished working on a tricky bar of music.

<p align="center">
  <a href="docs/media/piano-motion.webp"><img src="https://github.com/user-attachments/assets/57038f56-4dc3-4334-abfe-aaccaff245f7" width="760" alt="Qixue practising at the piano · 4K"></a>
</p>

A few days later you serve the same ball. This time the robot sends it straight to your backhand. **You logged off. Life went on.**

## 🧩 Architecture

The residential prototype runs on **Unreal Engine 5 and C++**. Pixel Streaming 2 and WebRTC let people interact with it in a browser. Our goal is for players and robot training systems to share the same world state and physics.

[![The current streaming stack and five planned layers, from user interaction to world state](https://github.com/user-attachments/assets/b10639be-1fd8-43b2-9140-5948adc66d33)](docs/media/world-architecture.svg)

<details>
<summary>🏓 From planning practice to landing a return</summary>

Each resident will have an independent agent harness. A language model will use long-term memory to plan a practice session. During a rally, a vision-language-action model and a control policy will use visual, tactile and joint observations to adjust footwork and paddle angle. The simulated landing point will give the robot feedback for its next swing.

We plan to describe assets, spatial relationships and physical properties in OpenUSD, then use Newton and NVIDIA Warp to accelerate dynamics and parallel simulation. Each degree of freedom will have a single solver responsible for updating it.

</details>

## 🏡 The First World

The house and grounds cover about **1,687 m²**. A five-stop lift connects two basement levels, two floors above ground and a rooftop terrace.

[![Watch the courtyard change from spring dawn to winter night in 20 seconds](https://github.com/user-attachments/assets/65efbbd0-bb00-43c2-b7a4-7b6278a4ddbc)](docs/media/seasons-day.mp4)

<a id="tour" name="tour"></a>

<details>
<summary>🗺️ <strong>House tour</strong> · 6 areas, 68 viewpoints</summary>

[![One courtyard in spring morning light, at summer noon, at autumn dusk and on a winter night](https://github.com/user-attachments/assets/7b82ab86-e3bf-43c8-9f60-301b74175849)](docs/media/seasons-grid.webp)

Select an area to see its floor plan and numbered views. Furniture and planting positions are approximate. The room guides are in Chinese.

| Area | Spaces | In motion |
| --- | --- | --- |
| [Garden](docs/house/garden.md) | Lawn, pool and water features | [Seasons](docs/media/seasons-grid.webp) |
| [Ground floor](docs/house/ground.md) | Living and dining rooms, guest suite and laundry | [Living room](docs/house/ground.md#lounge) |
| [Upper floor](docs/house/upper.md) | Bedrooms, study and south gallery | [Bedroom](docs/house/upper.md#suite) · [Study](docs/house/upper.md#study) |
| [Roof](docs/house/roof.md) | Outdoor dining and lookout | — |
| [B1](docs/house/lower.md) | Garage, workshop and utilities | [Utilities](docs/media/utility-motion.webp) |
| [B2](docs/house/deep.md) | Sports, cinema and recreation | [Games](docs/house/deep.md#play) · [Pool](docs/house/deep.md#pool) |

📐 [Drawing A-02 · Plans and south elevation](docs/media/a-02.png) · The footprint is about **240 m²** on the ground floor and **160 m²** upstairs.

</details>

## 🤝 Human–Robot Interaction

We moved the same cup of coffee **6.4 cm** sideways in the simulation. A slow movement spilled nothing. A quick movement spilled about **24 ml**.

We want people to demonstrate steady wrist movements with motion capture and force-feedback gloves. Researchers could then restore the moment the cup was lifted, swap control policies and compare completion times and spillage.

<a id="quick-start"></a>

## 🚀 Getting Started

### Explore the complete villa on Windows

**[Download the free Windows x64 playtest · 7.47 GB](https://huggingface.co/datasets/umiskky/RobotLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true)** · [Build notes and SHA-256](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1) · [Terms](https://huggingface.co/datasets/umiskky/RobotLife-Assets/blob/main/playtest/TERMS.txt)

Extract the entire ZIP. Run `MirrorLife.exe` with the `Engine` and `Qilan` folders beside it. The rooms, audio and runtime are included. Allow 18 GB free and use a GPU supporting DX12 and Shader Model 6. No Unreal Editor installation is required.

Start in the garden. Press `Esc` for the villa directory, `H` for controls, or `Shift + 1–6` to visit the residents. Take a turn at the piano, pilot a drone from the roof or join a table-tennis match downstairs. Press `L` in the menu to switch languages.

[![The Windows main menu over the live 3D courtyard](docs/media/windows-villa.png)](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1)

### Bring Amu into the kitchen

[Download the standalone SDK · 148 KB](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip) to try the examples without the full repository. Run the commands below from the extracted SDK folder.

From the repository root, run the following commands with Python 3.10 or later. They use the standard library and download about 106 MiB. Import `kitchen.glb` into Blender, switch to the scene camera and play the timeline to see Amu reach for the kettle.

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen.glb
```

Run `python tools/download_assets.py --list` to see download sizes. Each file is checked against its SHA-256 digest. The downloader leaves local edits intact. `--pack all` fetches the development data and skips the Windows game.

| First experiment | Start here |
| --- | --- |
| Inspect the playing surface and world coordinates | [Read a GLB and its cameras](examples/load_scene/) |
| Swap the kettle or import an OpenUSD room | [Convert, check and render scenes](tools/scene/) |
| Change a motion or put an obstacle in the sweeper's path | [Motion editing, staging and cleaning](examples/residents/) |
| Change the paddle angle to clear the net | [Simulate a return in C++17](examples/simulate_ball/) |
| Check six returns against recorded simulation samples | [Replay a rally](examples/replay_rally/) |

### Build the simulations

Use CMake 3.16 or later and a C++17 compiler. These examples and tests work offline.

```bash
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

With Visual Studio on Windows, run `.\build\Release\simulate_ball.exe --stroke normal --spin-rps 12 --angle 12`. Change the final `12` to `10` and compare net clearance. Single-configuration generators put executables directly in `build/`.

### Browse the showcase

Open `docs/index.html` in a browser or `docs/house/index.html` for the [house tour](#tour). Select a room number, use the arrow keys to change views and click an image to enlarge it. The showcase, tour and [motion previews](docs/media/preview/) work offline.

**Films** · [Four seasons in 20 seconds](docs/media/seasons-day.mp4) · [A Little Closer trailer](docs/media/residence.mp4) · [Interactions](docs/media/simulation.mp4)

**Robot demos** · [Quadruped on the lawn](docs/media/site/meadow.mp4) · [Setting down the kettle and lighting the burner](docs/media/site/kettle.mp4) · [Table tennis](docs/media/site/rally.mp4)

## 🧭 Roadmap

| Stage | Scope |
| --- | --- |
| Available | Residential prototype with seasons, day and night, connected appliances, browser interaction and a 68-view tour. |
| In progress | Object contact, liquids, fabrics, character motion and force-feedback glove design. |
| Next | Shared observation and action interfaces, VR and exoskeleton teleoperation, state restoration and parallel evaluation of robot bodies and control policies. |
| Longer term | Residents continue living while players are offline. Memories, relationships, weather and the flow of supplies shape what happens next. |

## 📦 Assets & Community

Three skills capture our workflows for [development and verification](.agents/skills/robotlife-dev/SKILL.md), [realistic scenes](.agents/skills/afterlight/SKILL.md) and [digital characters](.agents/skills/humanoit-character/SKILL.md). We plan to release creation tools, asset specifications and simulation interfaces in stages.

[MirrorLife 3D Assets on Hugging Face](https://huggingface.co/datasets/umiskky/RobotLife-Assets) includes four static scenes, 25 props, 88 materials, five original robot models and six motion clips. The architectural model covers the building and garden. The real-time game has additional detail. This source release covers standalone simulation, motion and scene tools. The complete UE project remains separate.

Original code uses [Apache-2.0](LICENSE). Retain applicable copyright notices and [NOTICE](NOTICE) on redistribution. Original developer assets and example CSV data use [CC BY 4.0](https://huggingface.co/datasets/umiskky/RobotLife-Assets/blob/main/LICENSE.md). Commercial use is allowed. Credit **MirrorLife · Mosi-AI**, link the license and note changes. Third-party material, showcase media, branding and the Windows game retain separate terms.

**A home is the starting point.** Together, we hope to build schools, hospitals and factories, then connect them into neighbourhoods and cities.

## 🌱 Become a contributor

**Someone is taking a nap. Which room should the robot vacuum clean first?**

Give MirrorLife an everyday challenge in an [issue](https://github.com/Mosi-AI/MirrorLife/issues/new). Describe the situation, what you’d like the robot to do and how you’d tell if it got it right.

We welcome [pull requests](https://github.com/Mosi-AI/MirrorLife/pulls) for 3D models, interactions, tests and documentation. Correcting a room label in the house tour is a great first contribution.

Thank you to everyone who shares ideas, tests the world and contributes changes. [Meet the contributors →](https://github.com/Mosi-AI/MirrorLife/graphs/contributors)
