# MirrorLife 场景工具 / Scene tools

先用 [加载示例](../../examples/load_scene/README.md) 打开一个文件。`metric_glb.py` 使用 Python 3.10+ 标准库，读取 [MirrorLife Assets](https://huggingface.co/datasets/umiskky/MirrorLife-Assets) 中 `scenes/` 与 `objects/` 的静态 GLB。文件包含单个内嵌二进制缓冲区、平铺的节点变换及三角形索引。打开大型住宅场景需要把二进制缓冲区读入内存。

## Python API

从 `tools/scene` 目录执行以下代码，并替换路径。`world=True` 会将独立器物放回原场景的初始位姿。

```python
from metric_glb import Scene

scene = Scene("table_tennis.glb")
print(scene.info["table"]["surface_center_m"])
for view in scene.info["cameras"]:
    print(view["id"], view["eye_m"], view["aim_m"])

triangle = next(scene.triangles("RallyPlayingSurface", world=True))
print(triangle)
```

`Scene.nodes` 按名称索引节点。`Scene.info` 对应 `asset.extras`。`Scene.world_from_file(point)` 将文件内的米制坐标转换到世界坐标。读取人物骨骼、动画或其他 glTF 文件时，请使用完整的 glTF 导入器。

## 校验与转换 / Verify and convert

从仓库根目录执行以下命令。`assets` 表示本地资产仓库根目录。仅校验 GLB 时可以只安装 NumPy。`--usd` 和转换脚本另需提供 `pxr` 的 OpenUSD Python 绑定。

```bash
python -m unittest discover -s tools/scene -p "test_*.py"
python -m pip install numpy usd-core
python tools/download_assets.py --pack all --out assets
python tools/scene/check_assets.py assets --id table_tennis
python tools/scene/check_assets.py assets --usd
python tools/scene/convert_usd.py assets/objects/kettle.glb kettle.usdc
```

校验工具读取 `scenes/manifest.json`、`objects/manifest.json` 和 `materials/manifest.json`，核对文件哈希、包围盒、拓扑、刚体参数和贴图。`--usd` 还会检查 USD 位姿、顶点、索引、材质绑定、引用路径和碰撞体。该检查针对本数据包的约定。

转换脚本读取单个 GLB，写入新的 `.usdc` 和相邻的 `<文件名>.maps/`。传入 `--maps` 可指定多个模型共用的贴图目录。转换器复用内容相同的贴图，遇到已有 USD 或内容冲突的贴图时停止。复制结果时请保留相对路径。转换采用米、千克和 +Y 向上。`/MirrorLife` 是默认根节点。`Visuals` 保存模型，`Views` 保存场景镜头，`Collision` 保存有物理参数的器物碰撞体。

## English

Use the [example](../../examples/load_scene/README.md) to inspect one GLB with the standard library. The reader supports the static, flat, indexed MirrorLife scene and prop profile. Accessor views reference the in-memory BIN chunk. `Scene.triangles(name, world=True)` yields transformed triangle vertices in metres.

Run the commands above from the repository root, replacing `assets` with your local asset repository. Tests use the standard library. Install NumPy for pack verification and OpenUSD Python bindings for USD checks and conversion. The checker compares manifest hashes, measured geometry, physics and images. The optional USD pass compares transforms, mesh topology, material bindings, dependencies and colliders.

Conversion writes a new USDC layer and a sibling `.maps` directory. Use `--maps` to share a directory between conversions. Existing maps must be byte-identical. Keep the layer and maps in the same relative layout. The default prim is `/MirrorLife`. USD Preview Surface approximates the glTF material response. Physics schemas appear only on objects with authored collision data.

## 重现预览 / Render a preview

在安装 Blender 5.0 的机器上，从仓库根目录执行以下命令。使用新的输出文件名。复现某一视角只需该视角对应的 GLB 和资产库中的 `previews/scene/manifest.json`。不需要下载预览 PNG 或额外贴图。

```bash
blender --background --factory-startup --python-exit-code 1 --python tools/scene/render_preview.py -- assets table_tennis view.png
blender --background --factory-startup --python-exit-code 1 --python tools/scene/render_preview.py -- assets kettle detail.png --width 640 --samples 8
```

Use Blender 5.0 in background mode and choose a fresh PNG filename. The matching GLB and `previews/scene/manifest.json` are sufficient. The script checks the model hash and triangle count before rendering with Cycles. Camera and lighting come from the manifest. The final pixels may vary across Blender versions or hardware.
