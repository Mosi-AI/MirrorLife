# 谢谢一起把这座家建起来的人

感谢分享工具、模型和录音的作者，也感谢每一位走进别墅、报告问题和提交改动的朋友。

### 制作工具

Avetis Zakharyan 和 Humanoit 社区分享的编辑器与拟合指南，帮助我们制作角色。Thomas Ricouard 写下了 Afterlight 的制作过程，启发我们用同一机位比较光照，再走进房间检查遮挡和亮度变化。

<details>
<summary>查看工具与制作指南的出处</summary>

- 角色制作　[Humanoit](https://github.com/azakhary/humanoit)　[上游 Skills](https://github.com/azakhary/humanoit/tree/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills)　[拟合指南](https://github.com/azakhary/humanoit/blob/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills/humanoit-fitting/SKILL.md)　[MIT license](https://github.com/azakhary/humanoit/blob/main/LICENSE)
- 灯光参考　[Afterlight 的制作过程](https://developers.openai.com/blog/building-afterlight-with-astra)
- 本项目指南　[角色制作 / Character production](../.agents/skills/mirrorlife-character/SKILL.md)　[场景与照明 / Lighting](../.agents/skills/mirrorlife-lighting/SKILL.md)　[工程开发 / Development](../.agents/skills/mirrorlife/SKILL.md)
- 建模与交换　[Blender & Cycles](https://www.blender.org/)　[OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD)　[Khronos glTF](https://github.com/KhronosGroup/glTF)　[glTF Validator](https://github.com/KhronosGroup/glTF-Validator)
- 几何运算　[Shapely](https://github.com/shapely/shapely)　[mapbox-earcut](https://github.com/skogler/mapbox_earcut_python)　[Embree](https://github.com/RenderKit/embree)　[embreex](https://github.com/trimesh/embreex)　[meshoptimizer](https://github.com/zeux/meshoptimizer)
- 地形与图像　[Rasterio](https://github.com/rasterio/rasterio)　[Pillow](https://github.com/python-pillow/Pillow)　[sharp](https://github.com/lovell/sharp)　[NumPy](https://github.com/numpy/numpy)　[SciPy](https://github.com/scipy/scipy)
- 网页与测试　[Node.js](https://github.com/nodejs/node)　[Vite](https://github.com/vitejs/vite)　[three.js](https://github.com/mrdoob/three.js)　[Playwright](https://github.com/microsoft/playwright)　[webpack](https://github.com/webpack/webpack)
- 串流与采集　[Epic Pixel Streaming Infrastructure](https://github.com/EpicGames/PixelStreamingInfrastructure)　[WebRTC](https://webrtc.org/)　[FFmpeg](https://ffmpeg.org/)　[imageio-ffmpeg](https://github.com/imageio/imageio-ffmpeg)
- 构建与发布　[Python](https://github.com/python/cpython)　[CMake & CTest](https://github.com/Kitware/CMake)　[7-Zip](https://www.7-zip.org/)　[Hugging Face Hub](https://github.com/huggingface/huggingface_hub)
- 游戏菜单与计分牌　[Noto Sans SC](https://github.com/google/fonts/tree/a85815a42757630ce188fdad368c2dfc444d4773/ofl/notosanssc)　[字图生成工具](../tools/menu/)
- 网站字体　[Ma Shan Zheng](media/type/mashanzheng-OFL.txt)　[Archivo](media/type/archivo-OFL.txt)

</details>

### 场景与材质

Blender 和 Cycles 用于建模与预览。Poly Haven、ambientCG 的作者分享了材质和道具。远山采用瑞士联邦地形局的地形与正射影像，经裁切、缩放和高程调整。车库里的两辆车来自 Abdul.Hannan 与 Panghu007。

<details>
<summary>查看场景来源与署名</summary>

- 材质　[Poly Haven](https://polyhaven.com/license)　[ambientCG](https://docs.ambientcg.com/license/)　[材质清单](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/materials/manifest.json)
- 《草地野餐》　篮筐纹理改编自 [MirrorLife · Mosi-AI](https://huggingface.co/datasets/umiskky/MirrorLife-Assets)（[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)），亚麻布纹理来自 [Poly Haven · Rough Linen](https://polyhaven.com/a/rough_linen)。
- 地形　Federal Office of Topography [swisstopo](https://www.swisstopo.admin.ch/en/terms-of-use-free-geodata-and-geoservices)，swissALTI3D 和 SWISSIMAGE
- 车辆　[Abdul.Hannan](https://sketchfab.com/3d-models/bugatti-veyron-164-f5e9b76a11604276aacd468c8332f4ea)　[Panghu007](https://sketchfab.com/3d-models/bentley-continental-gt-hi-be0eef815fe5423f8b2ebd2906701e07)　[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)，由 Matt Deitke 等人通过 [Objaverse](https://huggingface.co/datasets/allenai/objaverse) 归档。

</details>

### 居民与道具

感谢宇树、银河通用、iRobot 和 NTNU 的模型作者。年糕的步态、阿木的手指和小满的旋翼都需要独立运动。我们为此拆分了原模型的运动部件，调整坐标、法线和材质。

栖雪来自《再挤一挤》R23 的三段钢琴镜头。角色的面部和身体基于 Epic Games 的 MetaHuman，服装、配饰、演奏动作和手部对齐由 MirrorLife 团队制作。球室里握拍和发球的手来自 Miodrag Sejic。

<details>
<summary>按角色查看模型与许可</summary>

- 年糕　Unitree Go2，来自 [Newton Assets](https://github.com/newton-physics/newton-assets/tree/f8fb7abcbeba2318814a74f3eeb02780ad7925d6/unitree_go2)　[Isaac Lab](https://github.com/isaac-sim/IsaacLab)
- 阿木　Unitree G1，[Isaac Sim catalogue](https://docs.isaacsim.omniverse.nvidia.com/6.2.0/assets/usd_assets_robots_humanoid.html#unitree)　[Unitree's robot description](https://github.com/unitreerobotics/unitree_ros/tree/743b282fe037feace1e4a4b7e3439fbbdb16c4b6/robots/g1_description)
- 芝麻　iRobot [Create 3](https://github.com/iRobotEducation/create3_sim)，[许可](https://omniverse-content-production.s3-us-west-2.amazonaws.com/Assets/Isaac/6.2/Isaac/Robots/iRobot/Create3/LICENSE)
- 小满　NTNU [ARL-Robot-1](https://github.com/ntnu-arl/robot_model)，[许可](https://omniverse-content-production.s3-us-west-2.amazonaws.com/Assets/Isaac/6.2/Isaac/Robots/NTNU/ARL-Robot-1/LICENSE)
- 来来与回回　Shenzhen Galbot Co., Ltd. 的 [Galbot G1](https://docs.isaacsim.omniverse.nvidia.com/6.2.0/assets/usd_assets_robots_mobile_manipulator.html#galbot)　[Model license](https://omniverse-content-production.s3-us-west-2.amazonaws.com/Assets/Isaac/6.2/Isaac/Robots/Galbot/galbot_g1/LICENSE)。阿木的扫描器外壳也使用了这一来源。
- 栖雪　[人物来源和使用条款](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)　[MetaHuman](https://www.metahuman.com/en-US/license)　[Humanoit 素材说明](https://github.com/azakhary/humanoit/blob/main/public/licenses/index.html)。Petite 体型、Sora 05、Shadow Blonde 和 Soft Porcelain 的适用条款见人物包内 `ThirdParty/qixue-r23/NOTICE.md`。
- 持拍与发球的手　[Godot XR Tools hand models](https://github.com/GodotVR/godot-xr-tools/tree/master/addons/godot-xr-tools/hands)　[CC0](https://github.com/GodotVR/godot-xr-tools/blob/master/addons/godot-xr-tools/hands/License.md)

v0.2.1 UE 工程使用实机机器人。各模型的来源、改动和使用条件见[工程声明](../Unreal/NOTICE.md)。v0.1.1 的[开发版机器人](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/robots/index.json)使用单独设计的外形。

</details>

### 声音

Alexander Holm 录制的钢琴采样和 kinwie 制作的 FLAC 版，让我们能为每个琴键配上不同力度的声音。el_boss 分享了球撞到球拍和球台时的两种声音。

<details>
<summary>查看录音作者和使用条款</summary>

- 钢琴　[Salamander Grand Piano](https://github.com/sfzinstruments/SalamanderGrandPiano/tree/3382bf9496bba2486f5ab0de55a264d1dfc38404)　[CC BY 3.0](https://creativecommons.org/licenses/by/3.0/)。采样经裁切、混音、滤波、调音、电平调整和编码。
- 吉他与贝斯　[FreePats](https://github.com/freepats/electric-guitar-FSBS-direct)　[Karoryfer Samples](https://github.com/sfzinstruments/karoryfer.growlybass)　[Meta Creative Audio](https://github.com/facebookincubator/Meta-open-sound)
- 打击乐与管弦乐　[Versilian Studios, Karoryfer Samples and Austin McMahon](https://github.com/sfzinstruments/virtuosity_drums)　[Sam Gossner and Versilian Studios](https://github.com/sgossner/VSCO-2-CE)
- 古筝　[Pufermufin](https://freesound.org/people/Pufermufin/sounds/396868/) 和 [Chuhan Qiu](https://doi.org/10.5281/zenodo.10967527)，后者采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。
- 乒乓球　el_boss 的[球拍](https://freesound.org/people/el_boss/sounds/628635/)和[球台](https://freesound.org/people/el_boss/sounds/628637/)录音。

</details>

### 使用和署名

自研代码和资产可商用，使用时请注明 **MirrorLife · Mosi-AI**。

<details>
<summary>发布自己的作品前，查看许可要求</summary>

- 自研代码按 [Apache-2.0](../LICENSE) 发布。再分发请附上许可，保留适用的版权和 [NOTICE](../NOTICE) 声明，并标明修改。
- 自研开发资产和示例 CSV 采用 CC BY 4.0。请署名、链接许可、注明改动，并保留此前的修改说明。[署名示例](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md)
- 第三方素材、品牌、展示媒体和[游戏](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/playtest/v0.2.1/TERMS.txt)适用各自的条款。游戏使用 [Unreal Engine](https://www.unrealengine.com/eula/unrealengine)。随包的 `CREDITS.txt`、`NOTICES.txt` 和 `Licenses/` 保留各来源的完整声明。致谢不代表作者或机构为本项目背书。

</details>

<details>
<summary>English credits and licensing</summary>

Thank you to everyone who contributed tools, art, recordings, tests or code. The sections above group the original sources by production tools, environment, cast and audio. The Windows build includes the full attribution files for its third-party components. See [Qixue’s credits and terms](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md) for the R23 film character, including MetaHuman and Humanoit components.

MirrorLife’s original code uses Apache-2.0. Include the license, applicable notices and change notices when redistributing. Original development assets and example CSVs use CC BY 4.0. Credit MirrorLife · Mosi-AI, link the license and identify changes. Third-party material, branding, showcase media and the game have separate terms. No endorsement is implied.

</details>
