# 渲染、优化与验收

## 看什么就拍什么

使用[生成的优化参考图](visual-iteration.md)时，把它单列为目标。前后对照的两侧都必须来自对应版本的 3D 工程。用同一渲染器复拍主机位，并用至少一个未参与改图的视角检查是否仍像同一个人、形体与穿戴是否合理。

先留一张不动灯的基线。调整期间锁定姿态、发型版本、镜头焦距和目标点、曝光、色彩变换、分辨率、抗锯齿和去噪。双图对齐后再观察鼻翼、耳侧、下睑、发根、手背和鞋带接触处。跨引擎对照看造型与明暗关系，不能把像素差等同于材质变差。

| 变更 | 优先检查 | 常见误判 |
| --- | --- | --- |
| 五官、眼神 | Eyes、FaceFront、FaceTurn、Portrait | 正面正常但侧眼穿睑。镜片遮灰会连带降低虹膜饱和度 |
| 发量、柔顺度 | Portrait、Look、Crown、Hairline、Temple、Rear | 发根阴影过薄像秃斑。过度提锐或低采样像毛躁 |
| 体态与衣料 | Figure、Front、Profile、Rear、Waist、Bodice | 近景透视改变头身比。体型变化引起抽绳、门襟和项链悬浮 |
| 手脚与佩饰 | Hands、Sandals、侧面 | 仅看正面会漏掉指甲悬空、交叉带穿插及脚底离地 |

## Blender 5.0

`Midnight.blend` 使用 Cycles、AgX - Medium High Contrast、曝光 −0.127。预置相机 01 至 05 的焦距依次是全身 83、肖像 92.5、服饰 87、手部 95、鞋履 81 mm。先用相机原视角再调灯。灯光位置按米。完整值在 `library/parameters.json → blender.lights`，灯面长宽、颜色与朝向可查 `polish.py`。

| 灯 | 位置 | 功率 | 宽 × 高 m |
| --- | --- | ---: | --- |
| Window | (−1.15,−1.29,2.42) | 79 | 1.00 × 1.74 |
| Return | (1.02,−0.98,1.32) | 18 | 1.24 × 1.93 |
| Hair light | (0.72,0.88,2.05) | 22 | 0.375 × 1.16 |
| Catchlight | (−0.14,−1.40,1.735) | 5 | 0.29 × 0.314 |
| Footlight | (0.21,−0.95,0.33) | 7.25 | 0.95 × 0.64 |

眼部另有两盏接收器受限的光源，避免用全局亮度修眼白。成品文件保留 96 采样、去噪、总反弹 9、透明 15、光泽 5、漫反射 3。当前 `cycles/satin` 三张图的实际批渲记录为 OptiX、90 采样。试调可先用 7–16 采样和较小分辨率看轮廓，检查微细法线与发丝时再升到目标尺寸并对比去噪前后。没有 OptiX 时不要指定该选项。

在 Windows PowerShell 从角色目录进行独立的单张复查。先让 `$blender` 指向已安装的 Blender 可执行文件。下面的 `check_blender.py` 校验的是当前 Midnight 基线，改了目标根数或角色后要据实际目标换验收条件。它只在新运行内写图，测试输出使用较低采样。

```powershell
$trial = Join-Path (Resolve-Path 'runs').Path ('review-' + [guid]::NewGuid().ToString('N'))
$stage = New-Item -ItemType Directory -Path (Join-Path $trial 'study')
& $blender -b --factory-startup --disable-autoexec --python-exit-code 1 --python './high-detail/check_blender.py' -- $stage.FullName './MidnightStudio/SourceArt' 12 40 02
if ($LASTEXITCODE -ne 0) { throw 'Blender 校验未通过' }
```

预览位于新目录的 `cycles/02.png`。只查数据时改用 [只读探针](assets.md)，不会创建试渲目录。

## UE 5.9

- 打开 `/Game/Midnight/Maps/L_Midnight`，在大纲的 `04   Cameras` 选相机，驾驶查看。`stage.py` 中的 target 与 offset 以 cm 表示。主摄为全身。肖像目标 (6.2,0,151)，偏移 (109,−18,2.5)，画面高 42.5 cm，输出 1408 × 1744。水平视角用 `2 atan(画面高 × 宽高比 / (2 × 相机距离))`，再转角度制。
- 选择手动曝光，bias −0.72，停用物理相机曝光，白平衡 6260 K，AO 强度 0.56、半径 11.5。`stage.py` 的 Rect Light 用坎德拉，窗口主灯 9.65、反弹 5.37、发际轮廓 3.14、暖边 2.34、眼部 1.09。主光及发际灯打开 Deep Shadow。上述功率与 Blender 数字不可直接互换。
- 在 Movie Render Queue 加载 `/Game/Midnight/Cinema/Q_Midnight`，先复制任务设置或指定新的输出目录，避免覆盖 `Saved/Portraits/Satin` 的同名帧。使用已保存的队列无需运行建队列脚本。若要重建，`cinema.py` 会清空当前队列并改写所选序列，先核对目标。
- 终图为每机位一帧 PNG，Temporal 1，关闭额外 AA，空间采样 40。Portrait、Look、Eyes、FaceFront、FaceTurn 用 64。Engine Warm Up 10，Render Warm Up 4。强制 LOD 0，关闭 HLOD、运动模糊和景深，角色细节检查时保持同样设置。
- `cinema.py` 的环境变量 `MIDNIGHT_JOBS` 为英文逗号分隔的机位，默认只有 Figure 和 Portrait。`MIDNIGHT_RES` 默认 0.55，`MIDNIGHT_SAMPLES` 默认 12。完整重建时按 16 个机位设置，分辨率比例 1，基础采样 40，`MIDNIGHT_QUALITY=Satin` 对应上述成品输出。制作新测试分组时注意代码只对指定组名自动升到 64。
- 终图覆盖变量包括 `r.HairStrands.Visibility.MSAA.SamplePerPixel=8`、`r.HairStrands.Voxelization.Virtual.VoxelWorldSize=0.135`、`r.HairStrands.DeepShadow.SuperSampling=1`、`r.SSS.Quality=1`、`r.SSS.SampleSet=2`、`r.Tonemapper.Sharpen=0.08`。先核对引擎版本和本机支持情况。

## 用最小代价定位问题

| 现象 | 优先试验 | 判定和取舍 |
| --- | --- | --- |
| 皮肤发亮、像蜡 | 关掉额外补光做一张，恢复后逐个旁路细法线、反射调制、SSS | 高光形状随灯变先控光。阴影细节被散射抹掉再改尺度。只降低曝光会让眼睛跟着发灰 |
| 毛孔像砂纸、布纹摩尔纹 | 只关微细法线，分别看 100% 和最终显示尺寸 | 先校纹理尺度，再降低高频强度。优先检查 UV、mip 和采样，勿一味升级分辨率 |
| 发丝亮成一条、毛躁 | 固定发量，对比短发层和补充层开关。关闭提锐做局部试渲 | 异常随角度变主要查切线和粗糙分布。轮廓固定的突出发束先改曲线 |
| 渲染时间长 | 只测发生变化的部位，缩小画幅与采样。验证后补拍必要机位 | 在同分辨率、同采样和同设备下记录耗时。减少根数不能直接换算成相同百分比的速度提升 |
| 想用于实时或动画 | 另建目标预算和测试场景，量 GPU 时间、显存、帧间稳定性 | 可尝试分级网格、发束简化或发片、纹理分级、重新拓扑和绑定。当前交付没有验证这些能力 |

## 发布前检查

1. 重新打开保存的文件。Blender 检查 7 个角色分组，排除 100 个棚景三角面。UE 检查 7 组网格、23 张贴图、3 层可见发丝和 16 个机位。两端仅 Face 组相差 1 个三角面，见 [素材表](assets.md)。这个差异是本次记录，不能当成其他项目忽略面数差异的依据。
2. 复查穿戴清单、体态、眼镜、链条及脚底。用同机位图核实最终观感，检查 PNG 文件尾、尺寸和可解码性，失败时先识别缺失机位。重新渲染缺失项后确认主队列仍保留全部 16 个机位。
3. 结果放新运行目录。保持旧版和来源说明可追溯。对照页只比较相同姿态与相机。如果同时改了发量、材质和梳理，说明多个变量有变，不能将全部差异归因于一个参数。
4. 通用脚本的 `verify --deep` 检查清单时点的文件与参数一致性。结合应用内回读和实际画面才可判断新造型是否通过。
