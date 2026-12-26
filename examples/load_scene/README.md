# 加载场景 / Load a scene

从 [MirrorLife Assets](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) 下载 [table_tennis.glb](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/v0.1.1/scenes/table_tennis.glb) 到本地。单个 GLB 已含所需贴图。以下示例从代码仓库根目录执行，假设下载的文件放在仓库根目录的 `assets/scenes` 或 `assets/objects` 目录中。可换成任意本地路径。仅需 Python 3.10 或更高版本和标准库。

```bash
python tools/download_assets.py --pack table_tennis --out assets
python examples/load_scene/load_scene.py assets/scenes/table_tennis.glb --list
python examples/load_scene/load_scene.py assets/scenes/table_tennis.glb --node RallyPlayingSurface --rally 0 0 0.02
```

程序从三角面顶点和节点变换计算包围盒。`measured.size_m` 约为 `[2.740, 0.025, 1.525]`，对应桌板的长、厚、宽。`world_point_m` 为 `[24.75, -6.25, 0.56]`，表示球心在桌面中心上方 2 cm。

## 在场景中定位单件器物 / Place a prop

下载 [kettle.glb](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/objects/kettle.glb) 后可分别查看壶盖在器物自身和厨房世界坐标系中的位置。

```bash
python tools/download_assets.py --pack objects --out assets
python examples/load_scene/load_scene.py assets/objects/kettle.glb --node KitchenKettle_Lid
python examples/load_scene/load_scene.py assets/objects/kettle.glb --node KitchenKettle_Lid --world
```

输出为 JSON。`bounds_m` 是文件中完整资产的包围盒，`measured` 是此次测量的单个节点。`--world` 先计算节点在器物中的位置，再应用文件保存的初始世界位姿。器物质量和碰撞数据是仿真参数。可用 [工具](../../tools/scene/README.md) 核对下载的资产或将单个 GLB 转换为 USD。

## English

Download a GLB from [MirrorLife Assets](https://huggingface.co/datasets/umiskky/MirrorLife-Assets). Run the commands above from the repository root, replacing the example paths with your local files. Python 3.10+ and the standard library suffice.

- `--list` shows component names. `--node` measures a component from its indexed triangles.
- `--rally X Y Z` maps metres in the table-centred simulation frame to world coordinates. The sample returns `[24.75, -6.25, 0.56]`, 2 cm above the middle of the table.
- `--world` restores the original placement of a standalone object for node measurements. All coordinates are in metres in a right-handed frame with +Y up.

The [scene tools](../../tools/scene/README.md) include a Python API, optional USD conversion and checks for the downloaded models.
