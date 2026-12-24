# 附近的素材、参数与只读工具

## 定位

本仓库提供 Skill 和脚本。文中 Midnight 是制作案例，其角色工程和素材库单独维护。以下素材路径均相对角色目录。没有该项目时，仍可用制作配方、原生参数读取和 Blender 探针。不要为查资料自动下载模型或接管编辑器。

以下 PowerShell 示例从仓库根目录运行。工具用 Python 3.10+ 标准库。仅在已有 Midnight 素材库时运行检索和校验，将示例路径换成含 `library/assets.json` 的角色目录。其他角色可直接使用下文的 `scan`、`native` 或 `diff`。

```powershell
$skill = (Resolve-Path -LiteralPath '.agents/skills/humanoit-character').Path
$tool = Join-Path $skill 'scripts/character.py'
$root = (Resolve-Path -LiteralPath './assets/humanoit/projects/Midnight' -ErrorAction Stop).Path
python -B -X utf8 $tool --root $root find '脚趾甲' --status current
python -B -X utf8 $tool --root $root find '毛发' 'abc' --status current
python -B -X utf8 $tool --root $root verify --deep
```

- `library/index.html` 为离线素材库，`library/assets.json` 存路径、标签、大小、SHA-256 和图片尺寸，`library/parameters.json` 存分引擎参数。`find` 按所有搜索词共同匹配，可加 `--json`。状态 current 为在用，source 为中间源，history 为历史，tool 为制作脚本。检索时先限定状态，避免同名文件混用。
- `verify` 检查相对路径、大小、原生参数、快照与模型配置间的一致性。`--deep` 再逐项核对散列。该操作只读。改版后若报告变化，先判断是否符合任务，重新在应用内验证，再更新清单，保留原基线以便比较。清单没有收录全部试验、缓存、用户配置或本机环境。
- 缺少本地工程时，优先查现有工作区和用户给出的路径。局部交换包只含建模和贴图所需文件，不能用完整项目的清单验证它。

## 整理其他角色的模型

先把 `$target` 设成单个角色目录。`python -B -X utf8 $tool scan $target` 会把原生文件、模型、曲线、常见贴图与 UE 资源按相对路径列为 JSON。加 `--deep` 可计算每项 SHA-256。只生成标准输出，跳过环境、工程缓存和链接。工具不猜哪一版最新，图片也需按出处区分贴图与渲染。

整理时先从可打开的成品向外查依赖，再把匹配的源网格、材质槽、法线方向、单位、发丝坐标和授权说明放入同一索引。另列底稿和历史对照。按体貌或衣物部位做标签，提供当前机位样片。保留有相对引用的原路径。扫描结果只是盘点起点，没有替代项目专属的图层与参数验收。

## 查原生参数或比较两版

```powershell
$now = Join-Path $root 'Midnight-Home-Polished.humanoit'
$old = Join-Path $root 'runs/studio-PMYeEV/study/Midnight-Home-Polished.humanoit'
python -B -X utf8 $tool native $now --section digits.left
python -B -X utf8 $tool native $now --section creatorEyes.EyeLeft.Iris
python -B -X utf8 $tool diff $old $now
```

`native` 与 `diff` 可直接接收任意兼容的本地项目，不依赖素材库。工具按白名单读 ZIP 中的项目字段、左右部位值和穿戴名称，无需启动 Humanoit。`diff` 比较筛选后的字段，不能证明二进制附件、原始脸型数据、所有衣物网格或贴图相同。

## 查 Blender 已保存内容

下例的 `$blender` 是本机 Blender 可执行文件。使用单独后台进程，不保存文件。探针在标准输出中写出以 `CHARACTER_PROBE=` 开头的一行 JSON。

```powershell
$blend = Join-Path $root 'MidnightStudio/SourceArt/Midnight.blend'
$probe = Join-Path $skill 'scripts/blender_probe.py'
& $blender --background --factory-startup --disable-autoexec $blend --python-exit-code 1 --python $probe -- --midnight
if ($LASTEXITCODE -ne 0) { throw 'Blender 成品复核失败' }
```

`--midnight` 仅用于此版的曲线数量、灯光、贴图、眼睛、皮肤和三角面断言。在其他 Blender 5.0 角色上删去末尾的 `-- --midnight`，保留只读快照。该探针聚焦可见对象、`M_` 命名材质与所选输入，不求值完整着色图。`linked/` 表示实际信号来自上游节点。解析 `//Maps` 路径用 `bpy.path.abspath`，避免 Windows 将它误解成 UNC 路径。

## 找到正确文件

| 用途 | 路径与要点 |
| --- | --- |
| 原生编辑 | `Midnight-Home-Polished.humanoit`，2 万根原生发丝、10 件穿戴物。`Midnight-Home-Support.humanoit` 是精修底稿 |
| 可编辑高模 | `MidnightStudio/SourceArt/Midnight.blend` 与相邻 `Maps/`。独立静态网格、可编辑发丝、5 台相机和棚灯 |
| UE 成品 | `MidnightStudio/MidnightStudio.uproject`、同目录 Config 与 Content。打开工程再通过内容浏览器引用或迁移资源。单拎 .uasset 容易丢依赖 |
| 交换源 | `MidnightStudio/SourceArt/` 内 `SM_*.fbx`、`G_LongLayers.abc`、`G_Undercoat.abc`、`G_Volume.abc`、`Maps/T_*.png`、`surfaces.json` 与 `figure.json`。FBX 不内嵌贴图 |
| 当前渲染 | `runs/studio-4FbTFI/review.html`，`ue5/`、`cycles/satin/`、`cycles/close/`、`study/`。手部/鞋履 Blender 细节沿用 `runs/studio-BJW1qE/cycles/rooted/04.png` 和 `05.png` |
| 早期对照 | `runs/studio-BJW1qE/review.html` 对照 4.4 万和 8.2 万。`runs/studio-4FbTFI/source-82000/` 仅为发型恢复点，缺少相邻 Maps 和完整项目结构 |
| 脚本与来源 | 角色目录中的 `*.mjs` 与 `high-detail/`。`SourceArt/Surface-notices.txt`、`SourceArt/Groom-notices.txt` 保留贴图、模型与发型来源。对外转交前核对各自条款 |

### 网格与材质

下表均为 `SM_` 前缀。人物静态网格在 Blender 与 UE 合计分别为 3,436,412 与 3,436,411 个三角面。头发单独统计。Blender 棚景不算人物面数。

| 网格 | Blender | UE | 依赖与复用 |
| --- | ---: | ---: | --- |
| Anatomy | 1,775,628 | 1,775,628 | M_Face、M_Body。脸、唇、手足和躯干皮肤共用此网格 |
| Face | 264,252 | 264,251 | 双眼、睫毛、眉毛、牙齿。眼睛、牙釉质贴图和顶点色 |
| Nails | 48,360 | 48,360 | Manicure、Pedicure、Cuticle。配套 Nails_N、Toes_N |
| Outfit | 958,080 | 958,080 | 浅色棉上衣、格纹短裤、扣与抽绳。Cotton、Rib、Gingham |
| Accessories | 220,496 | 220,496 | 长短项链、手链、脚链。银、吊坠、珠宝、绒面等 |
| Shoes | 76,464 | 76,464 | 交叉带凉拖。Hide_C、Hide_N 及材质分区 |
| Frames | 93,132 | 93,132 | 黑框、镜片和铰链。眼球在 Face |

### 23 张贴图

`C` 是颜色，`N` 是 OpenGL 切线法线，`R` 是粗糙度。颜色才开 sRGB。其余按数据图读取。导入本例 UE 时 `N` 翻绿一次。

| 文件名在 T_ 之后的部分 | 分辨率 | 说明 |
| --- | --- | --- |
| Face / Body 各 C、N、R、AO、Cavity | 4096² | 10 张，分别来自 1001 / 1002 |
| Pores_N | 1024² | 1 张，项目程序生成的平铺微法线 |
| EyeLeft_C、EyeRight_C | 768² | 2 张，各自眼球贴图中心不同 |
| Enamel_C/N、Cotton_C/N、Gingham_C、Rib_N | 512² | 6 张，牙齿与服装 |
| Hide_C/N、Nails_N、Toes_N | 128² | 4 张，鞋履和甲面 |

需要原生角色、DCC 网格、引擎材质三者之间的数据路线时，回到 [制作顺序](production.md)。

## 本地高模交换包

以下说明仅适用于另行取得的 `Midnight-HighPoly-60k.zip`。该包携带可编辑的 Blender 工程、7 组 FBX、3 组 ABC、23 张贴图、成品参数、几何和材质描述、两份来源说明及 9 张 UE 样片。高模包不包含 UE 的 Content 和 Config，也不包含原生授权数据包。需要 UE 场景时直接用原有 .uproject。

将高模包完整解压到独立位置。打开 `Midnight/MidnightStudio/SourceArt/Midnight.blend`，保持 `Maps/` 相邻。查看 `Midnight/library/exchange.json` 内的路径与校验值。使用 [交换包工具](../scripts/pack_exchange.py) 验证。`$zip` 为文件路径。

```powershell
$pack = Join-Path $skill 'scripts/pack_exchange.py'
python -B -X utf8 $pack --check $zip
python -B -X utf8 $pack --root $root --check $zip
```

第一条只对包内清单做完整性检查，第二条还会比对本地基线。仅在确实需要新本地交付包时，传 `--root $root --out $newZip`，传入现有交付目录下未占用的 ZIP 文件名。脚本限定此版 Midnight，已存在的同名包会被拒绝写入。对外共享和本地存放分别处理，保留原始资源说明。
