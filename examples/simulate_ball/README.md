# 打开两度，能过网吗？ · Two more degrees

把来球绕球台局部 +X 轴的角速度设为每秒 12 转。普通回球时，拍面相对默认动作上仰 10°，球会触网。上仰 12°，球底越过网顶约 **9.86 mm**，落点约为 **(0.132, −0.603) m**。两个试验仅改变拍面倾角。

The same incoming ball clips the net with a +10° paddle tilt and lands in at +12°. Only the tilt changes. Try a different angle, spin or stroke, then inspect how the predicted bounce moves.

## 编译和运行 · Build and run

从仓库根目录开始，需要 CMake 3.16+ 和 C++17 编译器。无需 Unreal Engine、图形设备或联网。
Start at the repository root with CMake 3.16+ and a C++17 compiler. The examples run offline on a CPU.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
```

Windows · Visual Studio / PowerShell

```powershell
.\Release\simulate_ball.exe --stroke normal --spin-rps 12 --angle 10
.\Release\simulate_ball.exe --stroke normal --spin-rps 12 --angle 12
.\Release\simulate_ball.exe --csv
.\Release\rally_events.exe --seed 123
```

Linux / macOS · Make or Ninja

```sh
./simulate_ball --stroke normal --spin-rps 12 --angle 10
./simulate_ball --stroke normal --spin-rps 12 --angle 12
./simulate_ball --csv > comparison.csv
./rally_events --seed 123 > contacts.csv
```

## 改一次，比较一次 · What changes

| 参数 / Option | 对照方法 / Effect |
| --- | --- |
| `--stroke normal` / `loop` / `chop` | 普通、拉弧圈、削球。省略时比较全部三种。 Select a paddle policy or compare all three. |
| `--angle` | 相对该动作原拍面的倾角，−30° 到 +30°。正值向上打开。 A tilt offset, positive toward +Z. Default sweep −2°, 0°, +2°. |
| `--spin-rps` | 在触拍时覆盖来球绕局部 +X 轴的转速，−150 到 +150 转/秒。 Leave unset to preserve the incoming spin. Other spin components and the incoming position and velocity stay fixed. |
| `--csv` | 导出结果，空字段表示未发生该事件。 Results in SI units except angles in degrees and spin in turns/s. Missing events have empty fields. |

[shot.hpp](shot.hpp) 先运行发球和对方回球，再从相同的第三拍来球状态开始。`prepare` 规划挥拍，`run` 改变触拍瞬间的条件，调用实际拍面碰撞和后续球路求解。若想控制上旋或削球策略，改动 [QilanRallyBrush.h](../../src/gameplay/QilanRallyBrush.h) 后重新编译。`net(mm)` 表示球经过球网平面时的球底净空。`x(m), y(m)` 是对侧首次有效落台的位置。

[shot.hpp](shot.hpp) serves and waits for the opponent's return. `prepare` plans the third stroke. `run` varies conditions at contact, then solves the paddle impulse and ball flight. The tilt preserves the contact point relative to the paddle and the surface velocity. `net(mm)` measures the bottom of the ball relative to the net top at the crossing. Landing coordinates are shown only for a valid bounce on the far side.

## 对打事件 · Contact trace

`rally_events` 运行一局自动对打并将接触事件写到标准输出。`--seed` 是 32 位无符号整数，默认 2741525。时间从对打物理时钟起算。`x_m,y_m,z_m` 为接触面坐标，台面中心为原点，+X 朝本方右手，+Y 朝本方，+Z 向上。若需要项目内记录的球心轨迹，请看[六拍复验](../replay_rally/)。

`rally_events` exports the contact log of a fresh autonomous match. Each row contains an event ID, simulation time, surface type and contact point in table-local metres. The log suppresses resting contacts and coalesces very close net vibrations. See [recorded returns](../replay_rally/) for a separate set of ball-centre measurements.

## 接入工程 · Use the headers

```cmake
add_subdirectory(MirrorLife)
target_link_libraries(your_target PRIVATE MirrorLife::Rally)
```

把 `MirrorLife` 换成仓库相对路径。作为子目录引入时只提供 C++17 头文件库。独立版沿用住宅中的球路、挥拍、计分和通用随动机构，移除了与特定机器人网格及关节绑定的连接。示例只输出技术数据。

Replace `MirrorLife` with the relative checkout path. As a subdirectory the project defines only C++17 interface libraries. This extraction keeps the residence's flight solver, stroke planner, scoring and generic paddle follower. Model-specific robot rig bindings are omitted.

| 入口 / Header | 用途 / Use |
| --- | --- |
| [QilanRallyFlight.h](../../src/physics/QilanRallyFlight.h) | `QRally::Ball`, `Exchange`, `Score` · 飞行、碰撞和计分，物理步长 1/600 s |
| [QilanRallyMatch.h](../../src/gameplay/QilanRallyMatch.h) | `QRally::Match` · 发接球、暂停、对打和触球日志 / rally state and contacts |
| [QilanRallyBrush.h](../../src/gameplay/QilanRallyBrush.h) | `QRally::Brush::cue` · 挥拍策略 / stroke selection |
| [QilanClearance.h](../../src/physics/QilanClearance.h) | `QClear::sweep` · 平移有向盒连续碰撞 / translating oriented boxes. Standalone QClear uses cm. QRally uses metres. |

[回归测试 · Regression tests](../../tests/physics/rally_tests.cpp) · [Apache-2.0](../../LICENSE) · [NOTICE](../../NOTICE)
