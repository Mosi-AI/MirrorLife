# 形体、手脚与穿戴物

## 形体和衣料要同步检查

1. 用固定的全身正面和侧面图确认重心。量身高时从裸足足底到头顶，排除发丝和鞋底。本例身高 1663.86 mm，估算臂展 1661.30 mm。肩、肘、腕和指尖按关节折线测得上臂 254.55、前臂 238.37、手长 173.11 mm。`(上臂 + 前臂 + 手) / (前臂 + 手) ≈ 1.619` 仅用于本次审美校准。保留人物差异、自然落手高度及肘腕关系。
2. 原生 `detail.proportions` 取 arm 10、upper 1、lower 1，`localContours` 取 upperArmLength 12、forearmLength 3。让上臂外侧、肘弯和前臂的体积起伏彼此错开。检查侧面与抬臂前后袖口。固定站姿无法证明运动时袖口也合身。
3. 本例贴身上衣追求运动内衣的收束效果。`detail.breasts` 左右相同，spacing -22、width -3.5、lift 14、projection 4.5、roundness 29、upper 28、lower -8、gravity -12，physics.support 76。它们是美术参数。先检查上衣外轮廓、布料张力和正中褶皱，再决定是否调整身体。`check_blender.py` 按前方最突出点周围加权估算两侧间距，体表约 108.34 mm、衣料约 102.94 mm。比较时固定算法与截面，别把它当骨点间距。
4. 体态变化后重算服装。`refine.mjs` 先还原旧裁片和 drape，再在新体态上重建自定义裁片。纽扣按每个高度新旧上衣前缘的深度差同步移动，保留抽绳位置，重算 drape 键和缓存。拓扑不符或门襟异常跳动就停下核对。只移动身体容易留下穿插和悬空扣。

## 腹部与肚脐

- `home.mjs` 对前腹施加平滑遮罩，降低早期肌肉分界权重。原生 `detail.abdomen=-22`。先观察微侧光里的大体积过渡，把中线、外斜肌和下腹分开处理。衣摆下保持软过渡，避免把成排暗线画到颜色图。
- `geometry.py` 的 `refine_body` 先定位原始凹点，解除原来低分辨率凹陷，再以宽衰减场移向目标高度。原始 1048.63 mm，目标中心 1028.32 mm，精修后的最深点实测 1030.44 mm。中心与最深点不同来自非对称结构。不同身高或姿势时重新定位。
- `midpoint_split` 用几何边共享曲面中点，按面角插值 UV。先全身两轮曲率权重 0.95 / 0.85，再在腹部两轮 0.80 / 0.70。局部边界对仅一边或两边拆分的三角形补齐过渡，避免 T 形裂缝。本例皮肤有 887,816 个点和 1,775,628 个三角面。
- 凹部用约 4.37 / 7.62 mm 的横纵尺度分离大凹面、深窝、上缘和内褶。让中轴略偏、上方有短盖缘，下方柔和。几何负责侧影，`Veil` 仅轻微压暗凹陷并在肘、指节、脚跟调节冷暖。分别检查灰模、斜侧光和有色材质，避免把 AO 和顶点色重复压黑。

## 手指、脚趾和甲片

先确认部件。`SM_Anatomy` 提供手足与趾间皮肤，`SM_Nails` 包含左右共 20 片独立甲片及甲襞材质，`SM_Shoes` 只含凉拖。调趾甲时一起加载这三组。Blender 可按 `left bigtoe nail` 或 `right index nail` 选中单片。

### 原生调整顺序

先调指节和趾节，再修甲床覆盖、甲根和自由边，最后调色。保存时用 `checkedHandDetail` 和 `checkedFootDetail` 校验。`digits.left/right` 是甲片和关节形状，`look.handDetail.left/right`、`look.footDetail.left/right` 是表面细节。下面是成品滑块值，不能当成毫米或着色器的 0–1 系数。

| 控制位置 | 本例设置 |
| --- | --- |
| 手背 | tendon 54、tendonFlex 40、knuckle 65、cushion 29、ridge 52、veinRelief 13、veinColor 28、wrinkles 54。veinPattern 左 67、右 32 |
| 手指 | knuckleHeight 0.55，食指至小指 PipDefinition 依次 46 / 53 / 42 / 30，ShaftWidth -3 / -3 / -2 / -2 |
| 手甲 | fingerPlates 100、fingerPlateEdge 1.1、Taper 9、Arch 3、Thickness -0.1、Curve 2、Sheer 83、Fold -16、Gloss -10。Tint 47，RGB 226 / 162 / 148 |
| 脚背 | tendon 66、toeExtensors 47、bone 56、cushion 39、achilles 50、fineRelief 38、veins 38、veinRelief 42，pattern 左 55、右 38 |
| 趾间 | toeJointFullness 0.4，拇趾至小趾 ShaftWidth -5 / -6 / -5 / -4 / -3，JointRelief 40 / 41 / 40 / 34 / 28。nailOcclusion 32、toeOcclusion 46、toeShadowRange 8.2 |
| 趾甲轮廓 | toePlates 100。拇趾至小趾 NailPlateWidth 5 / -6 / -7 / -10 / -14，NailEdge 0.8 / 0.4 / 0.3 / 0.2 / 0.1。拇趾 NailSeat 48、NailArch -7、NailCorners 6，小趾 NailPlateLength -9 |
| 趾甲质感 | toePlateContact 51、toePlateFold -19、toePlateGloss -15、toePlateTranslucency 70、toePlateIvory 55、toePlateSatin 78、toePlateTint 56，RGB 208 / 149 / 135 |

`details.mjs` 的旧试稿里 toePlateContact 为 84，`refine.mjs` 后来改到 51。若甲片像浮在皮肤上，先看侧边接触和甲根深度，再调遮蔽。要保留甲床颜色、浅色自由边和弧形反射，不要给所有趾甲统一缩放。末趾应随宽度和弧度自然变化。

### Blender 和 UE 材质

| 材质 | 贴图和颜色 | 粗糙度 / 镜面 | Blender 涂层 / 涂层粗糙 | UE 涂层 / 涂层粗糙 |
| --- | --- | --- | --- | --- |
| `M_Manicure` | `T_Nails_N`，Veil × (0.92,0.89,0.94) | 0.32 / 0.35 | 0.348 / 0.187 | 0.32 / 0.17 |
| `M_Pedicure` | `T_Toes_N`，Veil × (0.96,0.97,1.08) | 0.35 / 0.34 | 0.348 / 0.187 | 0.27 / 0.21 |
| `M_Cuticle` | Veil × (0.96,0.94,0.95) | 0.49 / 0.30 | 无 | 无 |

两张甲面法线均为 128²，Blender Normal Map 强度 0.75。特写细节主要来自甲片边缘、顶点色、甲襞反差和软箱倒影。若微距仍不足，先按最终画幅检查甲面实际占用像素，再考虑重烘高分辨率局部图。不要把插值放大描述为新增细节。看 `Hands`、`Sandals` 和侧面接触阴影，确认甲片不漂浮、鞋带不穿皮肤、不同趾尖仍可辨识。

## 穿戴物

- **棉质居家服**保留浅色上衣和蓝格短裤。`M_IvoryCotton` 粗糙 0.71、`M_Sleeve` 0.72、`M_Gingham` 0.75，镜面均 0.27。上衣颜色和法线平铺 (15.31,39.626)，短裤格纹 (2,2)、织纹法线 (16.708,43.243)。先校格纹形变，再调微织纹。Blender 衣料噪声频率 1398、Bump 强度 0.38、距离 0.000153，Sheen Weight 0.146。领口、腰头使用 `T_Rib_N`，避免整件衣服同一种纹理。
- **交叉凉拖**在 `home.mjs` 中按踝关节建立局部坐标，生成鞋底、沿条和鞋床。两条鞋带沿脚背截面弧长采样，斜率约 ±0.46，交叉处额外抬高并平滑衰减。鞋底、沿条、鞋床和皮带粗糙度分别为 0.74 / 0.33 / 0.57 / 0.49。检查后跟、前掌和交叉点，不能只对着俯视图贴合。
- **首饰**先定衣领，再让长项链沿衣料外表面垂下。手链用 `hand_r`、脚链用 `foot_l` 的局部坐标，采样关节附近截面，按各方向的支撑距离校形并平滑。银材质金属度 0.89、粗糙度 0.21，链条和吊坠金属度 0.98、粗糙度 0.216 / 0.172。检查坠饰、纽扣、衣摆和发梢相互遮挡。静态贴合只保证当前姿态。
