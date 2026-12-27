# MirrorLife 工程地图

使用 v0.2.1 源码和同版资产。首次运行从[编译与启动](../Unreal/README.md)开始。命令均从仓库根目录执行。

## 从问题找到代码

下表的 C++ 文件都在 [Unreal/Source/Qilan](../Unreal/Source/Qilan/)。游戏从 `/Engine/Maps/Entry` 启动，`AQilanGameMode` 创建 `AQilanPawn`，再由运行时代码搭建住宅。

| 想改什么 | 先看哪里 | 怎样检查 |
| --- | --- | --- |
| 家具与建筑 | `QilanPawn.cpp` 的 `ReadSite`、`QilanData/world.json`、`Qilan/Meshes` | 查物件编号和网格引用，同名实例分别核对 |
| 碰撞与抓取 | `QilanDrops.cpp` 的 `ContactDirectory`，`QilanContact.cpp` 的 `LoadContacts`，`QilanHandling.cpp` 的 `Grab` 和 `Release` | 核对 `rigid.bin`，观察物体放下后能否稳定接触 |
| 阳光、灯具与天气 | `QilanLight.cpp` 的 `Clock`、`UpdateFixtures`、`UpdateExposure`，`QilanSquall.cpp` 的降雨 | 固定 `-QView=G1Kettle -QSeason=1 -QHour=11.5`，只改变一项条件 |
| 居民与设备 | `QilanPawn.cpp` 的 `VisitResident`，`RobotLifeRig.cpp`、`QilanSystems.cpp`、`QilanRally.cpp` | 试进出互动、再次接管，再检查能否恢复自主行动 |
| 琴房与栖雪 | `QilanScore.cpp` 的 `FQilanR23::TryLoad`、`QilanR23.cpp`、`QilanR23Cast.inl` 和 `QilanData/QixueR23.bin` | 按 `Shift + 2` 到琴房，检查演奏、按 `Enter` 接手和再次交还时的手腕、琴键与发丝 |
| 菜单与键盘 | `MLFrontDoor.inl`、`QilanPawn.cpp` 的 `LocalInput`、[中英文菜单字图](../tools/menu/) | 分别检查独立游戏与编辑器 Play 的按键 |

`tools/unreal-assets.json` 记录包名、文件路径、大小与 SHA-256。上述数据路径相对 `Unreal/Content/`。季节参数 `0–3` 对应春夏秋冬，`QHour` 用十进制小时。

栖雪沿用电影 R23 的[人物资产](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)。在开发版日志中查找 `QILAN_R23 ready parts=26 bones=342 frames=11430`。如未载入，先用 `python tools/unreal.py --pack qixue-r23 --verify` 离线检查，再核对 UE 插件内容。

## 在同一机位比较灯光

用同一台电脑和同一画质观察厨房。先让窗外的树影落在台面上，再看入夜后铜壶的高光来自哪盏灯。以下命令在 Windows PowerShell 里启动已编译的编辑器工程。每次关掉游戏窗口再执行下一条。

```powershell
$editor = "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe"
$homeProject = "$PWD\Unreal\Qilan.uproject"
& $editor $homeProject -game -QView=Island -QSeason=1 -QHour=10 -QLines=32767
& $editor $homeProject -game -QView=Island -QSeason=1 -QHour=21 -QLines=32767
& $editor $homeProject -game -QView=Island -QSeason=1 -QHour=21 -QLines=32765
```

最后两次只改厨房回路。观察水槽边缘和中岛的投影，隔壁客厅仍有灯光。`QLines` 的低两位分别控制客厅与厨房。天光随太阳高度和天气变化，表面材质不再额外叠加一层统一的提亮色。

替换中岛模型时，用 `-QNoIslandBacking` 关闭原水槽在软件 Lumen 下的五块间接光遮挡板。它们不参与碰撞。若修改了水槽开口，还要同步检查 `Valve_Island.tap` 和 `QilanLight.cpp` 中的 `BackIslandBasin`。

## 让助手移动一把餐叉

把 [AGENTS.md](../AGENTS.md) 中的任务交给助手，或直接复现。先在已安装的工程中定位天台长桌的三把同名餐叉。

```sh
python tools/editor/world_edits.py plan --world Unreal/Content/QilanData/world.json --preset setting --match EmberFork --rows
python tools/editor/world_edits.py apply --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
python tools/editor/verify_contacts.py --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
```

`Fork1` 需要是新目录。补丁只改 `objects[26479]`，X 从 15.31409 米到 15.32409 米，偏航从 −3.4° 到 −0.4°。最后一条命令按补丁重算并检查导出的两个文件，核对餐叉的 144 个碰撞顶点及范围外的字节。还可在 PowerShell 中列出改动的物件。

```powershell
@'
import json
from pathlib import Path
folders = ["Unreal/Content/QilanData", "Unreal/Saved/MirrorLife/Worlds/Fork1"]
a, b = [json.loads((Path(p) / "world.json").read_bytes())["objects"] for p in folders]
assert len(a) == len(b) == 27977
assert [i for i in range(len(a)) if a[i] != b[i]] == [26479]
print(b[26479][:3])
'@ | python -
```

用本地开发版加 `-MLWorld=Fork1 -QView=Basilico` 查看，去掉 `-MLWorld` 回到原场景。

## 分层验证

```sh
python -m unittest discover -s tests/assets -p test_unreal.py
python -m unittest discover -s tools/editor -v
python tools/editor/verify_contacts.py --world Unreal/Content/QilanData/world.json
python tools/unreal.py --verify
```

前两条只需 Python 3.10+。第三条用原始资产在内存中验证 45 件摆设的碰撞变换和未选范围的字节。最后一条核对下载的原件仍与发布清单一致。实机还需确认餐叉与桌面、邻近餐具的接触。要保存并重开全屋关卡，见[编辑器工具](../tools/editor/README.md)。
