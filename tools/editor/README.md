# 在 UE 里编辑住宅

**想改布局，先建一张夏季全屋地图。想在游戏里看到改动，先试移一把餐叉。** 两条路径都用同一份源资产，生成的文件独立保存。

从仓库根目录执行 `python tools/unreal.py` 获取工程资产。只想[移动一把餐叉](#移动一把餐叉)并校验摆放和碰撞，用 Python 3.10 及以上版本即可，无需安装 UE。以下命令均从仓库根目录执行。

## 打开全屋

按[工程说明](../../Unreal/README.md)编译编辑器目标，用 UE 5.9 打开 `Unreal/Qilan.uproject`。编辑器脚本使用 UE 内置 Python。

1. 保存手头的关卡并停止 Play 或 Simulate。在 **Tools → Execute Python Script…** 选择 `tools/editor/menu.py`，本次会话会出现 **Tools → MirrorLife**。
2. 选 **New map · Full summer layout**，生成带室内陈设和庭院的夏季全屋。首次加载可能需要几分钟。内存紧张时可从 **Table setting** 或 **Kitchen** 开始。
3. 在 Outliner 中展开 **MirrorLife**，选中物件后按 **F** 聚焦。移动、旋转或替换物件后保存关卡。再次打开时，在内容浏览器的 `Content/MirrorLifeDev` 下找到刚才的地图。

这里保存的是可编辑的静态布景。相机和两盏预览灯便于检查摆放。季节变化、角色、联动装置和物理交互由游戏运行时创建。开发关卡内的 Actor 标记为 Editor Only，直接在这张地图按 Play 不会启动完整漫游。修改网格或材质资产本身会影响其他引用它的场景，实验前可先复制资产。

| 要查看的范围 | 命令行选项 | 摆放数 |
| --- | --- | ---: |
| 夏季全屋 | `--preset complete` | 27,054 |
| 全部源记录，含重叠季节、替换件和暂态标记 | `--preset complete --season all --with-hidden` | 27,977 |
| 建筑与联动设备 | `--preset systems --season all --with-hidden` | 2,056 |
| 房间与陈设 | `--preset furnishing --season all --with-hidden` | 1,946 |
| 景观与远景 | `--preset planting --season all --with-hidden` | 23,975 |

菜单里的 **All source placements** 对应全部源记录。末三项合起来覆盖所有记录。默认把重复的景观网格合并到 Instanced Static Mesh 组件，仍可单独修改其中的实例。**Villa outline** 只放入 52 个轻量预览物件。

## 移动一把餐叉

打开 **Table setting**，在 Outliner 搜索 `EDIT 26479 EmberFork`。在 Details 中将世界坐标 X 从 `1531.409` 改成 `1532.409` 厘米，Yaw 从 `-3.4` 改为 `-0.4` 度。只选中这把餐叉，执行 **Export selected EDIT poses + contacts for local play**。

Output Log 会打印 `-MLWorld=…`。将完整参数传给本地开发版，配合 `-QView=Basilico` 在餐桌旁查看。补丁保存在 `Unreal/Saved/MirrorLifeDev`，匹配的 `world.json` 与 `rigid.bin` 保存在 `Unreal/Saved/MirrorLife/Worlds/<名称>`。省略参数即可回到原场景。此入口只面向本地开发版，在线串流和 Shipping 版本不接受它。

**命令行做法**　先用 `--rows` 核对三把同名餐叉的位置。第 `26479` 号沿 +X 移动 1 厘米，X 从 `15.31409` 米变为 `15.32409` 米。绕 Z 轴增加 3 度偏航（正方向从 +X 转向 +Y），从 `-3.4` 度变为 `-0.4` 度。

`fork.json` 填写最终的 `x_m`、`y_m`（米）和 `yaw_deg`（度）。高度 `z_m` 仅供核对。每次使用新的输出目录名，已有结果不会被覆盖。

```sh
python tools/editor/world_edits.py plan --world Unreal/Content/QilanData/world.json --preset setting --match EmberFork --rows
python tools/editor/world_edits.py apply --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
python tools/editor/verify_contacts.py --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
```

启动参数为 `-MLWorld=Fork1 -QView=Basilico`。若用编译好的编辑器启动游戏，可按下面的 PowerShell 示例运行。先将环境变量 `UE_ROOT` 指向包含 `Engine` 的安装目录。

```powershell
& "$env:UE_ROOT/Engine/Binaries/Win64/UnrealEditor.exe" "$PWD/Unreal/Qilan.uproject" -game -MLWorld=Fork1 -QView=Basilico
```

**哪些改动可以带回游戏？** `EDIT` 标出 45 件已配对碰撞面的餐具、餐巾、收纳和工具。每件相对原始位置可水平移动最多 3 厘米，偏航最多 15 度，保持高度、俯仰、滚转、缩放和网格不变。一次选中所有改动的原件再导出。工具会校验原始数据和每个碰撞分段，物件间是否相交仍需自行检查。

`REF` 和 `ISM` 物件可以在开发关卡里编辑并保存。要将这些改动移入游戏，还需更新它们对应的碰撞、机构或交互逻辑。菜单中的 **Export selected EDIT poses for preview** 仅导出补丁和预览场景，不生成碰撞文件。

## 重现验证

```sh
python -m unittest discover -s tools/editor -v
python tools/editor/world_edits.py plan --world Unreal/Content/QilanData/world.json --preset complete --season all --with-hidden
python tools/editor/verify_contacts.py --world Unreal/Content/QilanData/world.json
```

第一条无需 UE 或资产。第二条检查网格包是否齐全，并统计这些文件的大小，不含贴图、衍生数据缓存和编辑器内存。第三条在内存中测试全部 45 件摆设，检查 88,378 个顶点和 170,808 个三角形，确认所选范围外的字节完全相同。

要检查地图能否保存、卸载并重开，可在已编译编辑器目标的 Linux 工程中执行下列命令。令 `UE_ROOT` 指向包含 `Engine` 的安装目录，仓库路径避免空格。重复验证请更换 `VerifyHouse`，脚本不会覆盖已有地图。

```sh
"$UE_ROOT/Engine/Binaries/Linux/UnrealEditor" "$PWD/Unreal/Qilan.uproject" -run=pythonscript -script="$PWD/tools/editor/roundtrip.py --name VerifyHouse --preset complete --all-source" -nullrhi -nosound -unattended
```

成功时日志包含 `MLPROOF`。全量检查应恢复 4,161 个独立物件和 366 组实例，核对 27,977 条摆放的位置、旋转、缩放、网格和 73,109 个材质引用。最后临时移动餐叉，确认输出只改变第 26479 行，原始数据保持不变。该测试关闭渲染，不评价画质。

轻量验证可把 `--preset complete --all-source` 换成 `--preset setting --paired`，只重开餐桌布景并生成 `-MLWorld=Play_VerifyHouse` 可用的数据。

如只想建图，使用 `build_map.py --name MyHouse --preset complete`。表中的筛选选项也适用于此脚本，还可用 `--match 'Ember*'`、`--season winter` 或 `--group rooms`。位置筛选 `--box` 使用米制物件原点，部分建筑的原点在世界坐标零点。
