# 让角色动起来 · Animate a resident

在仓库根目录运行，使用 Python 3.10+ 和标准库。[下载工具](../../tools/download_assets.py) 按包获取 [MirrorLife Assets](https://huggingface.co/datasets/umiskky/MirrorLife-Assets)。用支持 glTF 动画的查看器或 Blender 打开输出文件，选择镜头并播放。再次导出时请换一个新文件名。

Run from the repository root with Python 3.10+ and the standard library. Open the resulting GLB in Blender or an animation-capable glTF viewer. Select the included camera and press play. Choose a new filename for each export.

## 厨房里的阿木 · Amu in the kitchen

```sh
python tools/download_assets.py --pack kitchen --pack residents --out assets
python examples/residents/stage.py --assets assets --role tea --output kitchen-tea.glb
```

在 4.1 秒处，阿木的左手指尖靠近壶柄。要修改动作，导出 CSV，编辑位姿后再拼回厨房。保留帧号、槽号和单位四元数。

At 4.1 seconds, the left fingertip approaches the kettle handle. Export the poses, edit the CSV, then place the new animation in the room. Keep frame and slot numbers in order and use unit quaternions.

```sh
python examples/residents/replay.py --assets assets --clip tea --time 4.1 --slot 39 --csv tea.csv
python examples/residents/replay.py --assets assets --clip tea --edited tea.csv --glb amu.glb
python examples/residents/stage.py --assets assets --role tea --actor amu.glb --output edited-kitchen.glb
```

## 来来和回回对练 · Two robots at the table

```sh
python tools/download_assets.py --pack table_tennis --pack residents --out assets
python examples/residents/stage.py --assets assets --role court --output match.glb
```

双机对练持续两分钟。`court_a` 和 `court_b` 分别对应客侧和主侧。球、球拍和比分按帧记录在 `assets/motions/court_objects.csv`。两侧共享同一时间轴，与[六拍回放](../replay_rally/README.md)分开。

The two-minute exhibition synchronizes the away and home clips with the ball, paddles and score in `court_objects.csv`. The [six-shot replay](../replay_rally/README.md) is a separate recording.

## 芝麻巡扫 · Zhima’s cleaning route

巡扫控制器可离线运行。修改 [Stops](../../src/residents/QilanServiceDrive.h) 可调整路线，首尾航点均为充电座。用 `--obstacle` 加入障碍，或用 `--recall` 观察中途返回、暂停和继续。

The C++17 controller runs offline. Edit [Stops](../../src/residents/QilanServiceDrive.h) to change the route, keeping both ends at the dock. Try an obstacle or recall the cleaner partway through a run.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target clean_run
```

Windows · Visual Studio

```powershell
.\build\Release\clean_run.exe --csv route.csv
.\build\Release\clean_run.exe --obstacle
.\build\Release\clean_run.exe --recall
```

Linux / macOS · Make or Ninja

```sh
./build/clean_run --csv route.csv
./build/clean_run --obstacle
./build/clean_run --recall
```

## 范围 · Scope

公开机器人采用原创几何。60 Hz 的 RLC1 文件记录各刚体的世界位姿，位置单位为厘米，旋转顺序为 XYZW。[回放工具](replay.py) 转为 glTF 米制坐标。仅在单独查看机器人时使用 `--local`。回放不改变壶、水或灶台状态，也不下发硬件指令。轻量示例 v0.1.1 只提供栖雪的琴房视角和站位。需要影片中的人物与动作，请看 [UE 5.9 工程](../../Unreal/README.md)和[栖雪人物包说明](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)。

The public models use original geometry. RLC1 stores world poses at 60 Hz in centimetres with XYZW rotations. [replay.py](replay.py) converts them to glTF metres. Reserve `--local` for standalone previews. Playback leaves the kettle, water and stove unchanged and sends no hardware commands. The lightweight v0.1.1 example provides only room views and placement for Qixue. See the [UE 5.9 project](../../Unreal/README.en.md) and [character guide](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md) for her film assets and animation.
