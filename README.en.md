<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/"><picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/mirrorlife-on-dark.png">
    <img src="docs/media/mirrorlife.png" width="290" alt="MirrorLife">
  </picture></a>
</p>

<p align="center"><strong>A Living World for Humans and Robots</strong>　<a href="README.md" lang="zh-CN">简体中文</a></p>

<p align="center">
  <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true"><img src="docs/media/nav/playtest-en.svg" alt="Download the free Windows playtest / 7.47 GB" width="32%"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets"><img src="docs/media/nav/library-en.svg" alt="3D assets / Hugging Face" width="32%"></a> <a href="https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip"><img src="docs/media/nav/toolkit-en.svg" alt="Download the SDK / Python + C++17" width="32%"></a>
</p>

[![Follow Niangao across the lawn and inside for a family portrait. Play the 4K trailer.](docs/media/preview/residence.webp)](https://mosi-ai.github.io/MirrorLife/media/residence.mp4)

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/media/residence.mp4">4K trailer</a> · <a href="https://mosi-ai.github.io/MirrorLife/house/">Tour</a> · <a href="https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1">Controls</a> · <a href="#quick-start">Examples</a></p>

## Follow Niangao inside

Amu is reaching for the kettle. Stay for tea, take Qixue’s seat at the piano, or ride the lift down to the second basement to return a robot’s serve.

[Download the free Windows playtest · 7.47 GB](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.1.0-Windows-x64.zip?download=true). Extract the whole ZIP and launch `MirrorLife.exe`. Press `L` for English and `Enter` to start in the garden. Move with `WASD` and drag to look around. `Esc` opens a directory of 21 places. Press `H` for controls.

<p align="center">
  <a href="https://mosi-ai.github.io/MirrorLife/media/site/meadow.mp4"><img src="docs/media/site/dog.webp" alt="Niangao on the lawn" width="32%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/site/kettle.mp4"><img src="docs/media/site/robot.webp" alt="Amu lifts the kettle" width="32%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/site/rally.mp4"><img src="docs/media/site/play.webp" alt="Lailai and Huihui at the table" width="32%"></a>
</p>

| Visit | What to try |
| --- | --- |
| `Shift + 1`　Niangao | Follow the dog through the garden. Rejoin with `R`. |
| `Shift + 2`　Qixue | Use `Enter` to play the piano or hand it back. |
| `Shift + 3`　Amu | Wait for the tea and press `N` to sip. Empty the cup to see a second brew. |
| `Shift + 4`　Zhima | Control cleaning and docking with `N`. Restore automatic mode with `Shift + N`. |
| `Shift + 5`　Xiaoman | Pilot the drone with `N`. Use `Q` to descend and `E` to climb. |
| `Shift + 6`　Lailai and Huihui | Join with `N`. Serve with `J`, aim with the arrow keys and leave with `Y`. |

<details>
<summary><strong>Windows screenshots and requirements</strong></summary>

The game runs offline on Windows x64 with DirectX 12 and Shader Model 6. Allow 18 GB for the ZIP and the extracted game. We recommend a discrete GPU and an SSD. Keep the `Engine` and `Qilan` folders beside `MirrorLife.exe`. The executable is unsigned. Minimum specifications are unconfirmed.

<p align="center"><a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md"><img src="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/overlook.png" alt="The villa in autumn · Windows playtest" width="49%"></a> <a href="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md"><img src="https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/tea.png" alt="Fresh tea in the kitchen · Windows playtest" width="49%"></a></p>

[![The Windows main menu over the live courtyard](docs/media/windows-villa.png)](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)

[![A first-person game of table tennis](docs/media/windows-rally.png)](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)

[Controls](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.md)　 [Build notes and SHA-256](https://github.com/Mosi-AI/MirrorLife/releases/tag/v0.1.0-beta.1)　 [Playtest terms](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/TERMS.txt)

</details>

<a id="quick-start"></a>

## Recreate a scene

[The developer collection](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) contains four static scenes, 25 props, 88 PBR materials, five original robot designs and six simulated motion clips. For a quick look, open the [textured table-tennis room, 20.7 MB](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/table_tennis.glb?download=true).

### Bring Amu into the kitchen

[Download the standalone SDK · 148 KB](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip) to try the examples without the full repository.

From the extracted SDK folder or the repository root, run the following commands with Python 3.10 or later. They use the standard library and download about 106 MiB. Import `kitchen.glb` into Blender, switch to the scene camera and play the timeline to see Amu reach for the kettle.

```bash
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen.glb
```

Run `python tools/download_assets.py --list` to see download sizes. Each file is checked against its SHA-256 digest. The downloader leaves local edits intact. `--pack all` fetches the development data and skips the Windows game.

Adjust the paths in each example to match your download location. With the commands above, use `assets/` from the project root and `../assets/` from `build/`. Choose a new output filename when generating another kitchen scene.

For the table-tennis GLB, use `--pack table_tennis`. For full validation with `tools/scene/check_assets.py`, add `--pack materials --pack objects` to that download or use `--pack all`.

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

### Browse the showcase offline

In a full checkout of the GitHub repository, open `docs/index.html` in a browser or `docs/house/index.html` for the [house tour](#tour). Select a room number, use the arrow keys to change views and click an image to enlarge it. The showcase, tour and [motion previews](docs/media/preview/) work offline.

**Films** · [Four seasons in 20 seconds](docs/media/seasons-day.mp4) · [A Little Closer trailer](docs/media/residence.mp4) · [Interactions](docs/media/simulation.mp4)

**Robot demos** · [Quadruped on the lawn](docs/media/site/meadow.mp4) · [Setting down the kettle and lighting the burner](docs/media/site/kettle.mp4) · [Table tennis](docs/media/site/rally.mp4)

## From spring mornings to winter nights

The house and grounds cover about **1,687 m²**. A five-stop lift connects two basement levels, two floors above ground and a rooftop terrace. [Walk through the house in your browser](https://mosi-ai.github.io/MirrorLife/house/).

[![Watch the courtyard change from spring dawn to winter night in 20 seconds](docs/media/preview/seasons-day.webp)](https://mosi-ai.github.io/MirrorLife/media/seasons-day.mp4)

<a id="tour" name="tour"></a>

<details>
<summary><strong>House tour</strong> · 6 areas, 68 viewpoints</summary>

[![One courtyard in spring morning light, at summer noon, at autumn dusk and on a winter night](docs/media/preview/seasons-grid.webp)](docs/media/seasons-grid.webp)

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

## How does a power cut change the wait for tea?

We estimate that **80%** of the objects in the residential prototype are interactive. Picking up a kettle, filling it, and heating the water are actions a robot can combine to make tea or prepare breakfast.

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/kitchen-motion.webp"><img src="docs/media/preview/kitchen-motion.webp" width="100%" alt="Setting the kettle on the stove · 4K"></a></td>
    <td width="50%" align="center"><a href="docs/media/utility-motion.webp"><img src="docs/media/preview/utility-motion.webp" width="100%" alt="Water, power and gas controls · 4K"></a></td>
  </tr>
</table>

During a simulated power outage, the basement booster pump stopped. Water flow dropped from **7.32 to 4.64 litres per minute**. At those rates, the robot waits about **4.7 seconds longer per litre**.



We moved the same cup of coffee **6.4 cm** sideways in the simulation. A slow movement spilled nothing. A quick movement spilled about **24 ml**.

We want people to demonstrate steady wrist movements with motion capture and force-feedback gloves. Researchers could then restore the moment the cup was lifted, swap control policies and compare completion times and spillage.

## How the world runs

The residential prototype runs on **Unreal Engine 5 and C++**. Pixel Streaming 2 and WebRTC let people interact with it in a browser. Our goal is for players and robot training systems to share the same world state and physics.

<details>
<summary>View the five-layer design</summary>

[![The current streaming stack and five planned layers, from user interaction to world state](docs/media/world-architecture.svg)](docs/media/world-architecture.svg)

</details>

<details>
<summary>From planning practice to landing a return</summary>

Each resident will have an independent agent harness. A language model will use long-term memory to plan a practice session. During a rally, a vision-language-action model and a control policy will use visual, tactile and joint observations to adjust footwork and paddle angle. The simulated landing point will give the robot feedback for its next swing.

We plan to describe assets, spatial relationships and physical properties in OpenUSD, then use Newton and NVIDIA Warp to accelerate dynamics and parallel simulation. Each degree of freedom will have a single solver responsible for updating it.

</details>

**You won yesterday’s rally with backspin. Would the same serve still work next week?** You can already play a match in the beta. Our longer-term goal is for the robot to review its mistakes after you leave and invite Qixue downstairs to practise.

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/media/site/rally.mp4"><img src="docs/media/preview/rally-motion.webp" alt="The robot rally" width="49%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/piano-motion.webp"><img src="docs/media/preview/piano-motion.webp" alt="The music room" width="49%"></a></p>

## Roadmap

| Stage | Scope |
| --- | --- |
| Available | Windows villa playtest, browser interaction, a 68-view tour, the standalone SDK and the first development assets. |
| In progress | Object contact, liquids, fabrics, character motion and force-feedback glove design. |
| Next | Shared observation and action interfaces, VR and exoskeleton teleoperation, state restoration and parallel evaluation of robot bodies and control policies. |
| Longer term | Residents continue living while players are offline. Memories, relationships, weather and the flow of supplies shape what happens next. |

## Assets & Community

Three skills capture our workflows for [development and verification](.agents/skills/robotlife-dev/SKILL.md), [realistic scenes](.agents/skills/afterlight/SKILL.md) and [digital characters](.agents/skills/humanoit-character/SKILL.md). We plan to release creation tools, asset specifications and simulation interfaces in stages.

[MirrorLife 3D Assets on Hugging Face](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) includes four static scenes, 25 props, 88 materials, five original robot models and six motion clips. The architectural model covers the building and garden. The real-time game has additional detail. This source release covers standalone simulation, motion and scene tools. The complete UE project remains separate.

Original code uses [Apache-2.0](LICENSE). Retain applicable copyright notices and [NOTICE](NOTICE) on redistribution. Original developer assets and example CSV data use [CC BY 4.0](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md). Commercial use is allowed. Credit **MirrorLife · Mosi-AI**, link the license and note changes. Third-party material, showcase media, branding and the Windows game retain separate terms.

**A home is the starting point.** Together, we hope to build schools, hospitals and factories, then connect them into neighbourhoods and cities.

## Become a contributor

**Someone is taking a nap. Which room should the robot vacuum clean first?**

Give MirrorLife an everyday challenge in an [issue](https://github.com/Mosi-AI/MirrorLife/issues/new). Describe the situation, what you’d like the robot to do and how you’d tell if it got it right.

We welcome [pull requests](https://github.com/Mosi-AI/MirrorLife/pulls) for 3D models, interactions, tests and documentation. Correcting a room label in the house tour is a great first contribution.

Thank you to everyone who shares ideas, tests the world and contributes changes. [Meet the contributors →](https://github.com/Mosi-AI/MirrorLife/graphs/contributors)

## Acknowledgements

Thank you to Avetis Zakharyan and the [Humanoit](https://github.com/azakhary/humanoit) community for their character tools and [skills](https://github.com/azakhary/humanoit/tree/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills), and to Thomas Ricouard for sharing [how he built Afterlight](https://developers.openai.com/blog/building-afterlight-with-astra).

The work of many people lives in this house, from the home rendered in [Blender](https://www.blender.org/) and scenes shared through [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) to the paddle hand from [Godot XR Tools](https://github.com/GodotVR/godot-xr-tools) and the [Salamander](https://github.com/sfzinstruments/SalamanderGrandPiano) piano samples. [Full credits, projects and licenses](docs/acknowledgements.md)
