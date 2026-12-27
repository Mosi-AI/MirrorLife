# Develop with MirrorLife

[Back to the project](../README.en.md)　[Asset index](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/v0.1.1/manifest.json)　[简体中文](development.md)

You can inspect the home, edit a motion and verify a rally without Unreal Engine. Check the available files before choosing a workflow.

### What is available

| Download | Contents |
| --- | --- |
| [Windows 0.2.1 Beta](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/playtest/MirrorLife-v0.2.1-Windows-x64.zip?download=true) | 8.05 GB ZIP for offline play with standard and compatibility launchers. [Controls](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/README.en.md) · [SHA-256](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/SHA256SUMS) |
| [Standalone SDK](https://github.com/Mosi-AI/MirrorLife/releases/download/v0.1.0-beta.1/MirrorLife-v0.1.0-SDK.zip) | 148 KB of independent Python and C++ examples for data v0.1.1. Clone the repository for AI workflows |
| [Unreal Engine 5.9 and C++](../Unreal/README.en.md) | v0.2.1 includes six required packs (7.03 GB) for the villa, materials, robots, motion and Qixue. Edit lighting, weather and physics in source |
| [Qixue from the film](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true) | The six packs include `qixue-r23.zip`. Install just the character with `python tools/unreal.py --pack qixue-r23`. [Character guide and terms](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md) |
| Source geometry | Optional 1.11 GB with `python tools/unreal.py --authoring`. Includes 2,765 meshes, layout, materials and contact data for individual OBJ export or UE import |
| Static GLBs | [Exterior and garden](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/residence.glb?download=true) 321.1 MB, [kitchen](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/kitchen.glb?download=true) 71.5 MB, [music room](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/recital.glb?download=true) 38.5 MB, [table tennis](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/table_tennis.glb?download=true) 20.7 MB. These scenes overlap and omit areas of the interior |
| Objects and materials | 25 props and 88 PBR material sets. Use `--pack usd` for 29 OpenUSD scenes and objects with 264 maps. Keep the relative paths to `materials/maps/` |
| Lightweight residents · v0.1.1 | `python tools/download_assets.py --pack residents` includes five development robot designs and six 60 Hz simulation clips. This example provides only camera views and placement for Qixue |
| Lighting, weather and physics | Interactive systems run in the game. Some static assets include approximate mass and collision data. The SDK includes ball simulation and cleaning-route examples |
| [Research data](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/trajectories/rally/README.md) | Six simulated returns with 43 ball observations and 774 reconstructed frames. The two-robot exhibition is a separate recording |

### Upgrade an existing UE project

Use this option only for a **complete, unmodified v0.2.0 installation**. If any files are missing or edited, keep your work and clone into a new folder.

Close Unreal Editor. With the v0.2.1 source in your working tree, run `python tools/upgrade_unreal.py --dry-run` from the repository root. Review the changes before running `python tools/upgrade_unreal.py`. The lightweight v0.1.1 GLBs, resident anchors and standalone SDK are unchanged.

### Check a download

Run from the repository or SDK root using Python 3.10+ with the standard library. These commands download the room and trajectory data and verify SHA-256 digests offline.

```bash
python tools/download_assets.py --pack table_tennis --pack rally --out assets
python tools/download_assets.py --pack table_tennis --pack rally --out assets --verify
python examples/load_scene/load_scene.py assets/scenes/table_tennis.glb --node RallyPlayingSurface --rally 0.023 -0.9508 0.02
```

The centre of the ball at the first bounce of shot 35 should be `[23.7992, -6.25, 0.537]` metres in the right-handed, Y-up scene. Use the [scene loader](../examples/load_scene/) to check another point.

`python tools/download_assets.py --list` prints pack sizes. `python tools/download_assets.py --pack all` downloads 396 development files, about 806.61 MiB, and skips the game. Use `python tools/download_assets.py --pack objects` for the separate `assets/objects/kettle.glb` model. [Scene tools and dependencies](../tools/scene/)

### Edit a pose

After the [kitchen example](../README.en.md#quick-start), examine the underlying pose data.

```bash
python examples/residents/replay.py --assets assets --clip tea --time 4.1 --slot 39
```

The origin of part 39 at frame 246 is about `[29.429331, 1.246519, 9.078994]` metres in glTF space. RLC1 stores world poses in left-handed, Z-up centimetres and XYZW quaternions. The default animation is prebuilt. To see an edit, [export the CSV, rebuild the actor and stage it](../examples/residents/). Use a fresh filename.

### Build the examples

Use CMake 3.16+ and a C++17 compiler. The lightweight SDK includes five offline tests. The full checkout also tests gouache brushes, paper replacement and reset without installing Unreal Engine or downloading 3D assets.

```bash
cmake -S . -B build
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
cd ..
```

Try a different paddle angle with the [ball simulation](../examples/simulate_ball/) or compare residuals in the [replay](../examples/replay_rally/). Visual Studio usually places the programs in `build/Release/`.

### Work with an AI assistant

Clone the full repository and start with [$mirrorlife](../.agents/skills/mirrorlife/SKILL.md). [AGENTS.md](../AGENTS.md) lists the Unreal, lighting and character skills. Try this first task.

> Using only public files, find part 39 at frame 246 of the tea clip. In a new file, move the fingertip up one centimetre along glTF Y. Check its displacement and adjacent frames and export an animation for Blender. Keep the original data intact. Report what the replay shows and whether contact was simulated.

Read the [credits and licenses](acknowledgements.md), explore the [experiments and roadmap](inside.en.md), or [tour the home](https://mosi-ai.github.io/MirrorLife/house/).
