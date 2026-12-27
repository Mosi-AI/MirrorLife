# 在 Unreal Engine 中打开 MirrorLife

[English](README.en.md) · [工程地图](../docs/engine-map.md)

**v0.2.1 · Windows x64 · Unreal Engine 5.9.0**。从 GitHub 获取工程、配置和 C++ 源码，下载器从 Hugging Face 拉取配套资产。请自行安装 UE 5.9.0、匹配的 Visual Studio C++ 游戏开发工具链与 Windows SDK，以及 Python 3.10+。琴房使用《再挤一挤》R23 的原版栖雪。

## 1. 获取资产并预检

### 升级已有的 UE 工程

仅适用于**完整安装且未修改的 v0.2.0 工程**。如果文件有缺失或改动，请保留原工程，另选目录克隆。

关闭虚幻编辑器。将工作区源码更新到 v0.2.1 后，在仓库根目录预览即将变更的文件。

```powershell
python tools/upgrade_unreal.py --dry-run
```

核对清单，确认无误后再升级并检查资产。

```powershell
python tools/upgrade_unreal.py
python tools/unreal.py --verify
```

### 在新目录安装

首次使用时，安装 Git，在准备存放工程的目录打开 PowerShell。已有工程请先阅读上面的升级说明。

```powershell
git clone https://github.com/Mosi-AI/MirrorLife.git
Set-Location MirrorLife
```

下面用 Epic Games 的常见安装位置举例。按实际路径修改第一行，`UE_ROOT` 应指向包含 `Engine` 的目录。在同一窗口中逐条运行，遇到错误先停下检查。

```powershell
$env:UE_ROOT = "$env:ProgramFiles\Epic Games\UE_5.9"
if (!(Test-Path "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat")) { throw "Check UE_ROOT" }
python tools/unreal.py --list
python tools/unreal.py
python tools/unreal.py --verify
.\tools\BuildWindows.ps1 -ProjectDir .\Unreal
```

完整住宅需要六个包，共 8,362 个文件，下载 **7.03 GB**，解压 **7.70 GB**。另给最大单个 ZIP（3.38 GB）、编译和着色器缓存留空间。下载中断可重跑。已有 ZIP 时可用 `python tools/unreal.py --archives ./packs` 离线安装。工具跳过已核验文件，发现改动会停下，原有工作可保留。

`--verify` 离线核对清单中的所有文件。PowerShell 预检核对工程设置、入口地图与关键资源路径。此时还没有编译。

### 栖雪的钢琴演奏

六个包已包含 [`qixue-r23.zip`](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true)。只检查人物时，可单独运行 `python tools/unreal.py --pack qixue-r23`，再用 `python tools/unreal.py --pack qixue-r23 --verify` 核对。进入整座别墅仍需装齐六包。

人物包包含 142 个 UE 资产和演奏轨道 `Content/QilanData/QixueR23.bin`。请保留 `Content/Midnight` 和 `Content/Qixue` 的目录结构。Hair Strands、RigLogic、ACL、Control Rig 和 MetaHuman Character 内容由 UE 提供。来源与使用条款见[角色说明](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)和 `ThirdParty/qixue-r23/NOTICE.md`。如需重新导入部件，请手动选择源文件。

## 2. 编译并进入别墅

```powershell
& "$env:UE_ROOT\Engine\Build\BatchFiles\Build.bat" QilanEditor Win64 Development "-Project=$PWD\Unreal\Qilan.uproject" -WaitMutex
if ($LASTEXITCODE) { throw "QilanEditor build failed" }
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Unreal\Qilan.uproject"
```

初次打开的是 **Entry** 空关卡。保持 `/Engine/Maps/Entry` 打开，点 **Play**，住宅随游戏启动而创建。点击游戏视口后，按 `Shift + 2` 到琴房，或按 `Shift + 3` 到厨房。在琴房按 `Enter` 接手钢琴，再按一次交还给栖雪。编辑器内可用 `End` 退出当前互动，`Esc` 结束 Play。加载成功时 Output Log 有 `QILAN_SITE`、`missing=0` 和 `QILAN_READY`。

想直接看游戏菜单，先关闭编辑器，再执行下面的命令。按 `Enter` 进入。钢琴、乒乓和放映厅的原生声音请用独立 Win64 游戏检查，编辑器的 Play 和 `-game` 模式不会启用这三路声音。

```powershell
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Unreal\Qilan.uproject" -game
```

## 3. 改一处，再检查效果

**编辑布局**　停止 Play，保存已有工作。从 **Tools → Execute Python Script…** 打开 `tools/editor/menu.py`，再选 **Tools → MirrorLife → New map · Full summer layout (large)**。生成的静态关卡可以编辑、保存和重开。要运行完整游戏，回到 Entry。保存这张关卡只改变布景，直接修改共享网格或材质会影响所有引用。

**在游戏中试摆**　[编辑器工具](../tools/editor/README.md) 支持 45 件标为 `EDIT` 的摆设。可水平移动至多 3 厘米、偏航至多 15 度，并同步静态碰撞。用下面的例子把天台的一把餐叉平移 1 厘米、旋转 3 度。

```powershell
python tools/editor/world_edits.py apply --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
python tools/editor/verify_contacts.py --world Unreal/Content/QilanData/world.json --patch tools/editor/fork.json --paired Unreal/Saved/MirrorLife/Worlds/Fork1
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Unreal\Qilan.uproject" -game -MLWorld=Fork1 -QView=Basilico -log
```

每次试改都用新目录。两条 `--paired` 路径的末级目录名和 `-MLWorld` 的值都要一致，示例中均为 `Fork1`。确认日志含 `MIRRORLIFE_WORLD Fork1` 和 `QILAN_READY Basilico`。缺文件时会退回默认住宅。去掉 `-MLWorld=Fork1` 再启动即可对照原件。这个选项仅供本地非 Shipping、非串流运行。

### 可选 · 单独导入一个网格

需要从原始几何重新生成网格时，再下载建模包（1.11 GB，解压约 2.44 GB）。先编译编辑器并关闭项目。下面把 `ClubTower` 导入独立的开发目录。

```powershell
python tools/unreal.py --authoring
python tools/unreal.py --authoring --verify
& "$env:UE_ROOT\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\Unreal\Qilan.uproject" -run=QilanBuild "-MLSourceDir=$PWD\source-assets\Authoring" -Only=ClubTower -unattended -NullRHI
```

检查日志里的 `MIRRORLIFE_IMPORTED /Game/MirrorLifeDev/Imports/SM_ClubTower`。重复导入会拒绝覆盖。该命令只创建静态网格，现有住宅仍引用原件。只想查看几何可用 `python source-assets/Authoring/read_mesh.py --mesh ClubTower --obj ClubTower.obj`。

## 4. 打包 Win64 Shipping

关闭编辑器。选择全新的输出目录，放在 `Unreal/` 之外。

```powershell
.\tools\BuildWindows.ps1 -ProjectDir .\Unreal -Build -ArchiveDir "$PWD\build\MirrorLife-Win64-01"
```

脚本编译、烘焙、归档并检查资源清单。默认打包当前 `Content/`。要把本地试摆做进游戏，先在独立工程副本中把经验证的 `world.json` 和 `rigid.bin` **一起**放到 `Content/QilanData/`，从该副本预检并打包。清单校验会识别这两份改动。保留干净副本即可恢复基线。

打包时，UE 会收录 `Content/` 下 `QilanData`、`RoomKit`、`RobotLife` 和 `Programs` 中的额外文件。脚本会列出清单外文件。确认全部是要分发的新增内容后，可加 `-IncludeExtraFiles`。建议用干净的工程副本发布。

内存紧张时可在打包命令末尾加 `-Jobs 1 -ConserveMemory`。自己打包后运行 `Windows/Qilan.exe`，保留同目录的引擎、资源和 `MirrorLife-Notices/` 声明。需要兼容模式时，启动参数加 `-noraytracing -QilanBudgetLight`。发布前还需在目标电脑实测，并核对[项目与引擎的分发条款](NOTICE.md)。
