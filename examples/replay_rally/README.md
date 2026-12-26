# 六次回球复验 · Replaying six returns

六次回球来自住宅原型的同一段仿真记录，普通、弧圈和削球各两次。程序从球拍离球后的首个状态包出发，重建球心曲线，单独预测球落到对面台面的位置。可离线复验，无需 Unreal Engine。

These six returns come from a recorded run of the residence simulation. There are two normal shots, two loops and two chops. The example reconstructs each arc and independently predicts its first landing on the far side.

## 运行 · Run

先按[编译说明](../simulate_ball/)完成构建，以下命令在 `build/` 中运行。CMake 已把 [shots.csv](data/shots.csv) 和 [samples.csv](data/samples.csv) 复制到 `rally-data/`。
Follow the [build instructions](../simulate_ball/) and run from `build/`. Both input files are included.

Windows · Visual Studio / PowerShell

```powershell
.\Release\replay_rally.exe
.\Release\replay_rally.exe --id 47
.\Release\replay_rally.exe --csv | Set-Content -Encoding ascii frames.csv
.\Release\replay_rally.exe --metrics | Set-Content -Encoding ascii metrics.csv
```

Linux / macOS · Make or Ninja

```sh
./replay_rally
./replay_rally --id 47
./replay_rally --csv > frames.csv
./replay_rally --metrics > metrics.csv
```

若已下载 [Hugging Face 轨迹](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/tree/main/trajectories/rally)，可将包含两个输入文件的目录作为第一个参数传入，例如 `./replay_rally ../trajectories/rally --id 47`。
To use the Hugging Face copy, pass the folder containing both CSV inputs as the first argument. Use `--id` to select one recorded paddle impact.

## 如何读结果 · Reading the numbers

```text
 ID  stroke    m/s   net(mm)      x(m)     y(m)   miss(mm)  sample(mm)
 47  chop      7.517    89.044     0.662   -1.048       0.365       0.232
```

第 47 次接触事件是削球。首包速度为 7.517 m/s。球底高出网顶 89.044 mm。独立预测的落点与记录相差 0.365 mm。球心曲线在各采样时刻的最大误差为 0.232 mm。

For event 47 the first packet reports 7.517 m/s. The ball clears the net by 89.044 mm. `x(m), y(m)` locate the predicted bounce. `miss(mm)` is the landing residual and `sample(mm)` the largest distance between the reconstructed and recorded centres at known times.

- [replay.hpp](replay.hpp) 先回推 `offset_s` 到碰拍时刻，再按 1/600 s 步长和末尾余量积分。从离拍到记录的落台时刻共取 129 帧，含两个端点。每拍独立计时。
- `--csv` samples 129 ball-centre states over each recorded flight, including both endpoints. Time starts at the paddle impact for each return.
- `--metrics` 单独调用 `QRally::Exchange` 寻找首次落台。预测过程只使用回推后的球状态，不读取记录的落台时间和位置。
- The landing prediction uses only the reconstructed starting state. Recorded bounce coordinates and time are reserved for comparison and curve sampling. Changing a landing marker by 30 mm trips the [regression test](../../tests/physics/rally_tests.cpp).

每拍的接触半径、记录末时刻球心和预测落点误差须各小于 2 mm，包采样最大误差须小于 1 mm，过网净空须大于 1 mm。超出阈值或输入有误时程序以非零状态退出。

The verifier requires a blade radius residual, endpoint error and landing error below 2 mm, a packet residual below 1 mm, and clearance above 1 mm. Invalid input or a failed check returns a nonzero exit code. These results measure agreement with a simulation recording. They do not establish real-world accuracy.

## 核对原始 3D 台面 · Check the 3D scene

在仓库根目录运行以下命令。第一条下载场景和轨迹，已有文件时可直接执行第二条。仅需 Python 3.10+ 和标准库。

Run from the repository root with Python 3.10+ and the standard library. Skip the download if the two asset packs are already available locally.

```sh
python tools/download_assets.py --pack table_tennis --pack rally --out assets
python examples/replay_rally/verify_scene.py assets/scenes/table_tennis.glb assets/trajectories/rally/replay.csv
```

[verify_scene.py](verify_scene.py) 从原始 GLB 读取桌面三角形，检查原记录的接触点和重建末帧的球底投影是否都在台面上，并测量过网时球底与球网模型最高点的高度差。六拍共 774 个世界坐标，最小净空约 88.9 mm。球网模型包含网柱，因此与 C++ 按名义网高计算的结果略有不同。

The check reads the original GLB vertices and tests both the recorded contact and the reconstructed endpoint projection against tabletop triangles. It compares the ball bottom at the centre plane with the maximum mesh height, including the posts. This is a geometry check at the crossing and landing. The C++ solver handles collisions.

也可把第二个路径替换为上文的 `build/frames.csv`。追加 `--world-csv` 可输出 glTF 世界坐标系的球心数据。若修改过输入，传入 `--shots path/to/shots.csv`。

Replace the second path with your own `build/frames.csv` to check a freshly reconstructed flight. Add `--world-csv` to emit the centres in glTF world coordinates, or use `--shots` to supply a different reference table.

## 坐标与授权 · Coordinates and license

局部原点在台面与球网的中心交点，+X 为本方右手，+Y 朝本方，+Z 向上。位置以米计，转速为弧度每秒。球心落台高度为 0.020 m，台面接触点高度为零。

Table-local axes point right for the home player (+X), toward home (+Y) and up (+Z). To place a ball centre in the world-positioned glTF scene use `[24.75 + y, -6.27 + z, 0.56 - x]` metres. See the [scene loader](../load_scene/load_scene.py).

[代码 · Code](../../LICENSE) Apache-2.0 · [NOTICE](../../NOTICE)

[data/](data/) 下的两个 CSV 与 Hugging Face 轨迹按 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 共享。修改后再分发请标明变化。
Credit the CSV data to [MirrorLife · Mosi-AI](https://github.com/Mosi-AI/MirrorLife), link the license and identify changes.
