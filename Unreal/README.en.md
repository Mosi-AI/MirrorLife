# Open MirrorLife in Unreal Engine

[简体中文](README.md) · [Engine map in Chinese](../docs/engine-map.md)

**v0.2.1 · Windows x64 · Unreal Engine 5.9.0**. GitHub hosts the project, configuration and C++ source. The downloader retrieves the matching assets from Hugging Face. Install UE 5.9.0, a compatible Visual Studio C++ game development toolchain and Windows SDK, and Python 3.10+. The piano scene uses Qixue’s original R23 character from the film.

## 1. Install assets and check the project

### Upgrade an existing UE project

Use this option only for a **complete, unmodified v0.2.0 installation**. If any files are missing or edited, keep your work and clone into a new folder.

Close Unreal Editor. With the v0.2.1 source in your working tree, preview the changes from the repository root.

```powershell
python tools/upgrade_unreal.py --dry-run
```

Review the list. If it matches what you expect, run the upgrade and verify the assets.

```powershell
python tools/upgrade_unreal.py
python tools/unreal.py --verify
```

### Install in a new folder

If this is your first visit, install Git and open PowerShell in a folder where you want to keep the project. For an existing installation, see the upgrade instructions above.

```powershell
git clone https://github.com/Mosi-AI/MirrorLife.git
Set-Location MirrorLife
```

Set `UE_ROOT` to the folder containing `Engine`. Replace the example path below with your installation path. Use the same PowerShell session and check each step before continuing.

```powershell
$env:UE_ROOT = "$env:ProgramFiles\Epic Games\UE_5.9"
if (!(Test-Path "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat")) { throw "Check UE_ROOT" }
python tools/unreal.py --list
python tools/unreal.py
python tools/unreal.py --verify
.\tools\BuildWindows.ps1 -ProjectDir .\Unreal
```

The full home needs six packs with 8,362 files, **7.03 GB** to download and **7.70 GB** installed. Reserve extra space for the largest ZIP (3.38 GB), the build and shader caches. Repeat the install command to resume. To use local ZIPs, run `python tools/unreal.py --archives ./packs`. The installer skips verified files and stops if it finds local changes.

`--verify` checks all indexed files offline. The PowerShell preflight checks map settings, modules and required asset paths. Compilation comes next.

### Qixue at the piano

The six packs include [`qixue-r23.zip`](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true). To inspect the character separately, run `python tools/unreal.py --pack qixue-r23` and `python tools/unreal.py --pack qixue-r23 --verify`. Install all six packs to play the villa.

The pack contains 142 UE assets and the performance track `Content/QilanData/QixueR23.bin`. Keep the `Content/Midnight` and `Content/Qixue` folders intact. UE supplies Hair Strands, RigLogic, ACL, Control Rig and MetaHuman Character content. See the [character guide](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md) and `ThirdParty/qixue-r23/NOTICE.md` for credits and terms. If you reimport a component, select the source file manually.

## 2. Build and explore

```powershell
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" QilanEditor Win64 Development "-Project=$PWD\Unreal\Qilan.uproject" -WaitMutex
if ($LASTEXITCODE) { throw "QilanEditor build failed" }
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Unreal\Qilan.uproject"
```

The editor opens an empty **Entry** map. Keep `/Engine/Maps/Entry` open and press **Play** to assemble the home at runtime. Focus the viewport. Press `Shift + 2` for the piano or `Shift + 3` for the kitchen. At the piano, press `Enter` to take over and again to return control to Qixue. In Play, use `End` to leave an activity and `Esc` to stop. Look for `QILAN_SITE` with `missing=0` and then `QILAN_READY` in the Output Log.

For the game menu, close the editor and run the command below. Press `L` for English and `Enter` to start.

```powershell
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Unreal\Qilan.uproject" -game
```

Check piano, rally and screening-room audio in a native Win64 game. The editor, including `-game`, leaves these three audio paths disabled.

## 3. Make one change

**Edit the layout.** Stop Play and save your work. Run `tools/editor/menu.py` from **Tools → Execute Python Script…**, then choose **Tools → MirrorLife → New map · Full summer layout (large)**. You can edit, save and reopen this static layout. Return to Entry to play the full game. Changes to shared mesh or material assets affect every reference.

**Preview in game.** The [editor tools](../tools/editor/README.md) can update the pose and static collision of 45 objects marked `EDIT`. They support up to 3 cm of horizontal displacement and 15° of yaw. This example moves a rooftop fork 1 cm and turns it 3°.

```powershell
python tools/editor/world_edits.py apply --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
python tools/editor/verify_contacts.py --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Unreal\Qilan.uproject" -game -MLWorld=Fork1 -QView=Basilico -log
```

Use a fresh output directory for each edit. The last directory name in both `--paired` paths must match the `-MLWorld` value. All three use `Fork1` here. Look for `MIRRORLIFE_WORLD Fork1` and `QILAN_READY Basilico` in the log. Missing files fall back to the default home. Remove `-MLWorld=Fork1` to compare with the original. This switch works only in local, non-streaming development runs. Shipping ignores it.

### Optional · Import one source mesh

The geometry archive is a separate 1.11 GB download (2.44 GB extracted). Build the editor and close the project first.

```powershell
python tools/unreal.py --authoring
python tools/unreal.py --authoring --verify
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\Unreal\Qilan.uproject" -run=QilanBuild "-MLSourceDir=$PWD\source-assets\Authoring" -Only=ClubTower -unattended -NullRHI
```

Look for `MIRRORLIFE_IMPORTED /Game/MirrorLifeDev/Imports/SM_ClubTower`. The command creates a separate static mesh, leaves the live home unchanged and refuses to overwrite a previous import. To inspect it without Unreal, run `python source-assets/Authoring/read_mesh.py --mesh ClubTower --obj ClubTower.obj`.

## 4. Package for Windows

Close the editor and choose a new output directory outside `Unreal/`.

```powershell
.\tools\BuildWindows.ps1 -ProjectDir .\Unreal -Build -ArchiveDir "$PWD\build\MirrorLife-Win64-01"
```

The script builds, cooks, archives and checks required asset names. It packages the current `Content/`. To include a tested layout change, use a separate project copy and replace **both** `world.json` and `rigid.bin` under `Content/QilanData/` with the verified pair. Run preflight and package that copy. The original manifest will flag these edits. Keep a clean checkout to restore the baseline.

Package a clean checkout. UE stages additional files under `Content/QilanData`, `RoomKit`, `RobotLife` and `Programs`. The script lists unindexed files. If all listed additions are intended for distribution, append `-IncludeExtraFiles`.

For a memory-constrained build, append `-Jobs 1 -ConserveMemory`. Run your build with `Windows/Qilan.exe` and keep the engine, assets and `MirrorLife-Notices/` folder alongside it. Add `-noraytracing -QilanBudgetLight` for compatibility mode. Before distributing, test on the target PC and check the [project and engine license terms](NOTICE.md).
