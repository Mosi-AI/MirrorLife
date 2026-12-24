# 皮肤与五官的具体设置

## 确认数据来源

先在 `library/parameters.json` 里查成品。`humanoit` 是原生数值，`blender.materials` 是保存后节点输入，`unreal.report` 是回读结果，`unreal.skin`、`unreal.eyes` 等是制作脚本配方。`SourceArt/surfaces.json` 给出初始槽位，连上贴图后某些常量不再参与着色。下文色值除十六进制外按各自着色器里的数值标记。原生滑块保持原生量纲。

## 皮肤

**先定光，再看皮肤。** 选同一张上半身与一张脸部近景，检查额头、脸颊、鼻翼、颈部接缝和手背。锁住曝光，用宽主光看形体，侧光查毛孔。先排查有无重复套用色彩变换、过曝、脸身 UV 颠倒及法线绿通道反向。高光应随视角移动，在颊部较宽、鼻翼附近集中。消掉所有反射会让皮肤像粉笔。

### Humanoit 原生

从 `look` 读取基色 `#d8b098` 和 `skinLibrary=porcelain`。在相同的原生渲染管线里一次改一组。这里记录项目字段，实际界面标签可能不同。

| 目标 | 成品字段 |
| --- | --- |
| 基调 | `skinMelanin 6`、`skinWarmth 3`、`skinSaturation 91`、`skinFlush 21`、`skinBodyDefinition 55` |
| 色块与血色 | `skinPatchTone 26`、`skinPatchFlush 21`、`skinPatchSize 13`、`skinMottle 45`、`skinJoint 49` |
| 纹理 | `skinTexture 85`、`skinNormal 86`、`skinPoreScale 98`、`skinPoreZone 41`、`skinGrain 42`、`skinLines 12` |
| 平铺 | `skinTileWidth 92`、`skinTileBump 38`、`skinTileRough 68`、`skinTileColor 63` |
| 反射 | `skinRoughness 55`、`skinSpecular 46`、`skinOil 25`、`skinCheekOil -19`、`skinOilBreak 78`、`skinGloss 38`、`skinSweat 0` |
| 散射与遮蔽 | `skinScatter 78`、`skinRadius 1.05`、`skinIOR 1.42`、`skinIndirectAO 42`、`skinCrevice 52`、`skinCavity 50`、`skinFuzz 23` |
| 预览 | `pipelineSettings.realistic` 中 `microrelief 112`、`nailWindow 19`、`contactDetail 67`、`diffusion 15`、`deepDiffusion true` |

### Blender 5.0 / Cycles

在着色器编辑器选 `Midnight  |  Sculpt`，分别检查 `M_Face` 与 `M_Body`。图像前缀为 `T_Face_` 或 `T_Body_`。`C` 表示线性化后的颜色采样，`V` 为 `Veil` 顶点色，`R`、`AO`、`Cavity` 是各自贴图。颜色图设 sRGB，其余贴图设 Non-Color。两区各 5 张 4096² 贴图，共用一张 1024² 平铺毛孔。

1. 用 Multiply 串接 `C × (0.958, 0.905, 0.852) × V × (0.60 + 0.40 × AO)`，接 Principled BSDF 的 Base Color。细沟与大范围遮蔽分开。不要再把同一张 AO 以全强度烘黑。
2. 将 `Cavity × 0.149 + 0.157` 接 Specular IOR Level。确认本套图暗处是凹陷，再判断其他来源的反射遮蔽图是否要反转。别把教程里另一套 SO 图的极性照搬过来。
3. 主法线与细法线分开采样。`T_Pores_N` 面部 UV 乘 8，身体乘 26。复现本例用向量节点 `N + (Pores − (0.502,0.502,1)) × (0.73,0.73,0.16)`，再进切线空间 Normal Map，Strength 0.90。该式用于较弱细节，强细节应另测重定向法线混合。先让两个法线输入分别单独可见，再叠加。
4. Object 坐标送 3D Noise Texture，Scale 2750、Detail 2.45、Roughness 0.65。设其 Fac 为 `g`。用 `0.65R + 0.195 + 0.206g − 0.104` 接 Roughness。将同一纹理接 Bump 的 Height，Strength 0.167、Distance 0.000081。上一步法线接 Bump 的 Normal 输入，结果接 BSDF。这里依赖以米计的模型尺度，换单位应先校比例。
5. 成品用 Subsurface Weight 0.192、Scale 0.00235、Radius (1, 0.37, 0.21)，IOR 1.42，Sheen Weight 0.023、Sheen Roughness 0.78。初建时的 0.24 和 0.00255 在 `polish.py` 被覆盖。SSS 过强时先试缩短散射尺度，看鼻翼、嘴角和眼下的细边是否恢复。这里没有 8K 位移或单独的扫描毛孔。

`high-detail/surfaces.py` 的 `detail()` 使用固定种子 5833，叠加三档微孔和有方向的弱噪声，以周期差分求斜率再归一化。它会随主脚本重写源图。单独试验时把生成函数与输出路径隔离，检查平铺边界以及半身缩小后的闪烁。

### UE 5.9

在 `/Game/Midnight/Surfaces` 打开 `M_Face`、`M_Body`，核对二者使用 Subsurface Profile 和 `SSP_Porcelain`。颜色走 sRGB，遮罩关闭 sRGB，OpenGL 法线在本工程的 Texture 资产启用 Flip Green Channel。已翻绿的图不要再翻。

| 输入 | 该工程节点 |
| --- | --- |
| Base Color / AO | `C × Tint × V × (0.65 + 0.35 × AO.r)`，AO.r 另接 Ambient Occlusion |
| Roughness / Specular | `0.176 + 0.665 × R.r`、`0.14 + 0.152 × Cavity.r` |
| Profile 遮罩 | `0.34 + 0.39 × Cavity.r` 接该着色模型的 Opacity，保持皮肤表面不透明 |
| Normal | 用已解码的法线，`normalize(N + Pores × (0.804,0.804,0))`，脸身平铺 8 / 26 |
| Burley 配置 | 开启 Mean Free Path，颜色 (1,0.365,0.22)，Distance 0.213，World Unit Scale 1，IOR 1.4 |
| 双反射瓣 | Roughness0 / Roughness1 为 0.79 / 1.10，Lobe Mix 0.39。Profile Tint (0.76,0.68,0.59)，Surface Albedo (0.49,0.271,0.178) |

## 眼神、眼睑和眼镜

先看注视与眼白面积，再看亮度。正面、约 25° 侧面与近眼三张一起判断。镜片有灰雾时先暂时隐藏镜片做对照，眼睑或虹膜不合适时不要靠压暗整张脸补救。

| 部位 | 原生位置和当前值 |
| --- | --- |
| 眼睑 | `head.anatomy.left/right` 中 `lidUpper -69`、`lidLower -59`、`lidFoldHeight -6`、`irisHeight 8` |
| 眼白 | `look.eyeSource=creator`。在 `creatorEyes.EyeLeft/EyeRight.Sclera` 启用自定义 Tint (1.185,1.246,1.25,1)，血管强度 0.255、覆盖 0.235、TransmissionSpread 0.086 |
| 虹膜 | Iris.GlobalTint (1.02,1.129,1.184,1)，GlobalSaturation 1.21，LimbalRingSoftness 0.111，ShadowDetails 0.524 |
| 瞳孔与角膜 | Pupil.Dilation 1.178、Feather 0.133，Cornea.Size 0.178、LimbusSoftness 0.065，eyeWetness 69、eyeIrisDepth 67 |
| 眉睫 | browFill 18、browDensity 85、browSoftness 64。creatorLashes 中 FibreWidth 0.375、UpperLength 0.485、LowerLength 0.355、Clumping 0.37 |

- 调整**眼睑几何**时，`relax.py` 在眼角衰减，沿球面补偿深度，让上睑与睫毛根同步，轻抬下睑。检查标记 `RelaxedEyelids` 避免叠加。两侧开合在本例约 8.70 / 8.73 mm，位置取各自眼球中线。用 `lid_profile.py` 或前视轮廓核对，换模型后重新测量。
- 做**虹膜定位**时，高模把虹膜尺度设 1.081、注视偏移 0.031。左右贴图中心 U 为 0.48533 / 0.51314，Blender 的 V 为 0.5442，UE 为 0.4558。Blender 的 `Aim point` 用 V 加偏移，`Iris magnification` 的缩放输入为 1 / 1.081。UE 目标 V 减偏移。距中心约 0.36 至 0.50 渐变回原始 UV，锁住眼球外圈。只对这套 UV 有效。
- 调 **Blender 眼球**时，`M_EyeLeft/Right` 的 `Iris and sclera` 两色乘数为 (0.97,1.086,1.206) 与 (1.61,1.738,1.765)。按眼图绿色通道 0.112 至 0.338 分区。瞳孔边缘 0.064 至 0.074，Roughness 0.31，Specular IOR Level 0.16，Coat 0.363，Coat Roughness 0.048，Coat IOR 1.376。`Iris bounce` 6.48，`Corneal reflection` 4.38，仅让小窗反射照到指定对象。镜片 Alpha 0.014，粗糙度 0.043，镜面 0.24。
- 调 **UE 眼球**时，使用绿色通道遮罩 `saturate(4.6G − 0.66)`，虹膜和眼白分别乘 (1.015,1.128,1.232) 与 (1.247,1.318,1.329)。眼白结果限制到 0–1，Pupil radius 0.066。Roughness 0.281，Specular 0.206，Clear Coat 0.39，涂层粗糙度 0.075。镜片 Opacity 0.019、Roughness 0.047、Specular 0.224。
- 区分**发灰、过白与视线呆滞**。眼白发灰先比镜片和眼部反光，偏白先检查遮罩是否溢出、增益是否截白。下方白边太宽先核对视线、虹膜面积和下睑。每轮只改一项，同时检查两眼聚焦与高光位置。保留眼睑投影、虹膜外圈和小面积反光。

## 其余五官

- 嘴唇与鼻部属于 `SM_Anatomy`。原生嘴唇用上下两色 `#bb7162` 和 `#b3766d`，lipTint 56、lipDefinition 47、lipFeather 43、lipFine 60、lipScattering 34、lipGloss 14。先固定唇峰、口角和闭合线，再小幅调整色差与湿润度。高模从脸部贴图读取，若要额外湿润感应先做唇区遮罩，不能提高整脸镜面。
- 鼻尖和颊部先看侧影。该人物 `anatomy.left` 的 tipRound 11、tipLift 1、alarSpan -10、bridgeSpan -10、cheekLift 3、apple 14。分别查左右参数，保留该角色的固有差别。换人时不要套用这些身份参数。
- 眉毛与睫毛分别用真实几何和 `Veil`，粗糙度 0.66 / 0.54。Blender 眉毛 Alpha 为 `clamp(1.23 × 顶点 Alpha + 0.177)`。牙齿使用 `T_Enamel_C/N` 与顶点色，粗糙度 0.39。避免套用为透明毛发卡片准备的贴图工作流。
