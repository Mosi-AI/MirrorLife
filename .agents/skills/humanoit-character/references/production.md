# 从原生造型到可编辑高模

## 先选起点

- 从文字或定妆图起稿，先按[形象设计与实渲改图](visual-iteration.md)确定人物特征。第一版可渲染后就做一次对照，先解决多角度下的形体偏差，再投入高模和材质制作。已有精修工程直接从当前版本渲染。
- 只改发量、肤质或眼睛时，从对应成品着手。UE 出图用保存的工程，Blender 编辑用相邻贴图完整的源文件。重跑旧导出会丢掉后期梳理、眼睑修形和材质覆盖。
- 做新人物时复用步骤、节点关系和检查工具。先换身份、姿态、骨点和服装，再重测。Midnight 的网格序号、关节坐标、UV 中心和局部雕刻遮罩有明确适用对象。
- 在角色目录建立独立的 `runs/<运行编号>`。记录角色源文件、所用程序版本、输入散列、试渲机位与变更参数。跨版本只发布已验收的目标文件。不要重排旧的 `runs`，对照页会引用它们。
- 下文脚本路径相对角色目录。这个案例使用 Humanoit 上游 `d808f7e`、Blender 5.0、UE 5.9。脚本是阶段工具，多数会写入本地项目。先定位其读写边界，不在唯一成品上从头执行。

## 1　原生造型和服装

1. 初始样片见 `render.mjs`。在 `asian` 基础角色上读取 `sora-05` 脸部配方，使用 `relaxed` 姿态、`Midnight` 穿搭、`shadow-blonde` 发型和这版库中的 `eyePresets[3]`。核实库条目名称和 ID，再用 `checkedPair` 验证双眼。这里的黑框眼镜居家成品经过多次改造，不能靠一个预设名还原。
2. 原版在 `Midnight.humanoit`。`home.mjs` 生成居家服、鞋和首饰，`details.mjs` 对甲片、关节和部位色差作初调。`swim-render.mjs --home` 与 `--details` 走不同入口，后者读 `Midnight-Home.humanoit`。早期衣橱试样是旁支，无需逐件重做。
3. `high-detail/refine.mjs` 用 `checkedHandDetail`、`checkedFootDetail` 规范化两侧参数，做体态、贴身衣物和扣位复查。`Midnight-Home-Support.humanoit` 是当前原生精修的底稿。`native_polish.mjs` 修改双眼、眼睑和发型，原生当前稿为 `Midnight-Home-Polished.humanoit`。
4. 当前项目使用 `high-detail/studio.mjs` 在本机另起隔离浏览器和运行目录，引用同级环境的 `upstream` 与 `runtime`。使用前检查端口 5896 是否空闲。冲突时换隔离端口或直接读现有工程。`--polish` 读取 Support，`--measure` 读取 Studio，默认读取 Detail。`--study` 从新运行目录的 `request.json` 读试验单。`finish` 表示本次请求完成后退出，`save` 会写出原生项目。下面是独立精修试验单的例子，未开启导出。

```json
{"id":"hair-check","shots":["portrait","bust","crown","eyes"],"scale":1.07,"save":true,"finish":true}
```

5. 在原生编辑器里等衣料贴图加载完再拍照。重新打开存档，核对 `project.json` 和同包的 `wardrobe.json`。只改发丝时，保留衣橱、文件附件和姿态。对比工具只查选定参数，严格验收另比衣橱、附件字节和未改的项目字段。

## 2　分开存几何、贴图和发丝

优先复用授权范围内已有的本地输入。新导出依赖角色和发型各自适用的许可。保留原始声明。`high-detail/bridge.mjs` 展示了分路导出的边界。使用本次确实允许导出的资源，不让脚本代替本人作新决定。

| 输入 | 本例位置 | 需要保留的信息 |
| --- | --- | --- |
| 贴合后的 GLB、Maps ZIP | `runs/studio-BJW1qE/fitted/` | 角色、服装、眼镜和饰品共用原点。头发另走曲线，防止重复显示 |
| 原生测量 | `runs/studio-BJW1qE/study/study.json` | 关节、对象顺序、`Hair Studio fibers` 世界矩阵 |
| 发丝与原始数据 | `runs/studio-R8Jnwm/bridge/` | `MidnightStrands.zip` 内的控制点、造型分组和来源说明。另有早期 GLB、贴图和 ABC |
| 清理后的交换资产 | `MidnightStudio/SourceArt/` | 七组 FBX、三组在用 ABC、Maps、两个 JSON 和两个来源说明 |

重新导出后先核对 GLB 签名、网格清单、索引和 UV。`surfaces.py` 用本次 GLB 的图片与材质索引拆出 23 张 PNG。变化时按实际通道和槽名建立映射，不能只看文件名。脸与身体各拆颜色、法线、AO、粗糙、Cavity 五张。合并 UV 图集时先判定区域，本例图集中 U 的左右半区对应脸、身体，分离时 `u′ = 2u − region`、`v′ = 1 − v`。对跨过 U=0.5 的面先查拓扑，已经独立的 UDIM 不能再套这一步。UV 纵向翻转与法线绿通道转换是两件事。

## 3　Blender 高模制作顺序

各步骤在独立源目录内执行。脚本使用 `--` 后的位置参数。这里的 `fitted` 取上表的贴合目录，`source` 指目标工程的 `SourceArt`，`bridge` 指有原发丝包的目录。若需重建，准备匹配的工程布局、测量和服装。先备好对应源文件，避免从当前稿反复叠加相同变形。

| 阶段 | 文件与输入 | 输出及风险 |
| --- | --- | --- |
| 资产拆分 | `surfaces.py` 读 `fitted source` | 写 Maps、材质槽和来源说明 |
| 几何组装 | `build_blender.py` 读 `fitted source bridge` | 重置当前场景，导入带服装 GLB。调用 `geometry.py` 与 `blender_surface.py`。写成品路径下的初始 .blend、FBX 和 figure.json |
| 表面精修 | `polish.py` 读 `fitted source 预览名 分辨率百分比 采样数`，可接 `01 02` | 皮肤微细节、布料、清漆、棚灯与相机。带 `save` 会改写 .blend |
| 发根与角膜 | `root_layer.py` 读 `fitted source 预览名` | 带 `save` 写入短发、角膜和 `fitted` 上一级中的 undercoat.f32。旧版坐标只能作输入 |
| 眼睑和眼神 | `relax.py` 幅度 1，`natural_gaze.py` 用 1.081、0.031、6.48 | 两者前三项均为 `fitted source 预览名`。前者联动眼睑和睫毛并更新 Anatomy、Face。后者改变虹膜定位与反射。用 `save` 才会固化 |
| 柔顺版 | `volume.py` 读 `fitted source 预览名 bridge 新运行编号` | 从原曲线重新梳理。目标目录应已存在且与输入运行分开。带 `save` 同时改写 .blend 与目标运行内三组 f32 |
| 交接 | `undercoat.mjs`、`check_blender.py` 与 [发型说明](groom.md) | ABC 的本地输出指向 SourceArt。确认目标和旧文件状态后再导出 |

皮肤和配饰要分开处理。先烘入世界变换，保留角点 UV、平滑法线与 `Veil` 顶点色。需要静态展示的对象才烘焙姿态并解绑。保留带骨骼的需求必须从绑定阶段另行设计，不用已清理权重的成品反推。几何细分后核对材质边界、服装里层与接触面，再保存相对贴图路径。相邻的 `Maps/` 与 .blend 一起移动。

## 4　UE 导入与更新

1. 现成摄影棚直接打开 `MidnightStudio.uproject`。自建时按项目需要启用 PythonScriptPlugin、EditorScriptingUtilities、HairStrands、AlembicHairImporter 和 MovieRenderPipeline。看 `ue_common.py` 的项目检查与 `/Game/Midnight` 命名空间，换项目先调整作用域。
2. FBX 输出使用共同原点、`-Y` 前、`Z` 上、应用单位、三角化、线性顶点色、不嵌入贴图。`transfer_ue.py` 逐组组合，导入法线、MikkTSpace 切线、替换顶点色、自动碰撞和 Nanite 关闭，本例保留小面。已有资源默认跳过，指定刷新时限定类别，例如 `MIDNIGHT_ASSETS=Face,Anatomy,refresh`。按名字重绑材质，勿把几何槽序号当稳定 ID。
3. `surfaces_ue.py` 写入材质和散射配置。首次从零运行这版脚本时，旧 `hair()` 分支仍查找 `G_Midnight`。原始导入见 `import_groom.py`。改用三层方案时可在独立工程移除旧分支依赖，只使用 `style_ue.py` 的三种绑定。已有地图千万不要叠加旧的第四层。
4. `style_ue.py` 写入三种头发材质、宽度和阴影。新 ABC 已替换而同名 UE 资源仍在时，需要明确重导对应层。`stage.py` 新建并保存地图，`cinema.py` 会重写队列和所选序列。只改材质通常无需重建地图。保留人工机位和用户自己的队列。
5. 重新加载保存的地图，`verify_ue.py` 对照材质、贴图、三角面、发型和机位后写 `Saved/check-portrait.json`。完成 [同角度渲染验收](render-and-qa.md)。
