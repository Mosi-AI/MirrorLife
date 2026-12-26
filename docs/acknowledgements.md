# 致谢 / Acknowledgements

[MirrorLife](../README.md)　/　[English](../README.en.md)　/　[开发资产与署名](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/LICENSE.md)

从琴键的声音到持拍的右手，这座住宅里的许多细节都得益于开源社区。感谢分享代码、模型、工具和制作过程的每一位作者。

From a piano key to the hand holding a paddle, this home owes much to people who shared their work. Thank you for making it possible to build on it.

## 三套制作指南 / The project skills

- [角色制作 / Character production](../.agents/skills/humanoit-character/SKILL.md)　感谢 Avetis Zakharyan 和 [Humanoit](https://github.com/azakhary/humanoit) 贡献者。角色制作案例用到了开源编辑器、[上游 Skills](https://github.com/azakhary/humanoit/tree/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills) 和[拟合指南](https://github.com/azakhary/humanoit/blob/d808f7e7489907dcfe56f89d9ce6b816b25e8b45/skills/humanoit-fitting/SKILL.md)。The character study used their editor, fitting tools and guidance. [MIT license](https://github.com/azakhary/humanoit/blob/main/LICENSE)
- [场景与照明 / Lighting](../.agents/skills/afterlight/SKILL.md)　感谢 Thomas Ricouard 公开 [Afterlight 的制作过程](https://developers.openai.com/blog/building-afterlight-with-astra)。它启发我们在固定机位比较光照，再走进房间检查转身、遮挡和光线变化。His account of building Afterlight informed our visual review method.
- [工程开发 / Development](../.agents/skills/robotlife-dev/SKILL.md)　这份指南整理了团队的工程实践。下面列出实际用于开发、转换和验证的工具。The team documented its own engineering practice, using the tools below.

## 从模型到一间屋子 / Building the home

| 用在何处 / Use | 感谢 / Projects |
| --- | --- |
| 建模、材质与模型预览 / Modelling and rendering | [Blender & Cycles](https://www.blender.org/) · [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) · [Khronos glTF](https://github.com/KhronosGroup/glTF) · [glTF Validator](https://github.com/KhronosGroup/glTF-Validator) |
| 平面几何、三角化、射线相交和网格精简 / Geometry, ray queries and simplification | [Shapely](https://github.com/shapely/shapely) · [mapbox-earcut](https://github.com/skogler/mapbox_earcut_python) · [Embree](https://github.com/RenderKit/embree) · [embreex](https://github.com/trimesh/embreex) · [meshoptimizer](https://github.com/zeux/meshoptimizer) |
| 地形、图像与对照检查 / Terrain and image processing | [Rasterio](https://github.com/rasterio/rasterio) · [Pillow](https://github.com/python-pillow/Pillow) · [sharp](https://github.com/lovell/sharp) · [NumPy](https://github.com/numpy/numpy) · [SciPy](https://github.com/scipy/scipy) |
| 编辑器、自动化和浏览器预览 / Authoring and browser testing | [Node.js](https://github.com/nodejs/node) · [Vite](https://github.com/vitejs/vite) · [three.js](https://github.com/mrdoob/three.js) · [Playwright](https://github.com/microsoft/playwright) · [webpack](https://github.com/webpack/webpack) |
| 实时串流和画面采集 / Streaming and capture | [Epic Pixel Streaming Infrastructure](https://github.com/EpicGames/PixelStreamingInfrastructure) · [WebRTC](https://webrtc.org/) · [FFmpeg](https://ffmpeg.org/) · [imageio-ffmpeg](https://github.com/imageio/imageio-ffmpeg) |
| 工具、构建、测试与发布 / Tooling, tests and distribution | [Python](https://github.com/python/cpython) · [CMake & CTest](https://github.com/Kitware/CMake) · [7-Zip](https://www.7-zip.org/) · [Hugging Face Hub](https://github.com/huggingface/huggingface_hub) |

这些工具涉及不同制作环节。快速入门的下载、动作回放和 GLB 坐标查询只用 Python 标准库。完整场景校验另需 NumPy，USD 校验还需 OpenUSD 绑定。C++ 示例可以独立编译。

These tools serve different parts of production. The Python quick start uses only the standard library. Full scene validation requires NumPy, plus the OpenUSD bindings for USD files. The standalone C++ examples have their own [build instructions](../README.en.md#quick-start).

## 角色与道具 / Residents and props

Windows 版采用了下列素材。Hugging Face 开发包的机器人使用独立制作的几何，具体范围见[机器人索引](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/robots/index.json)。

The following credits describe the Windows game. The developer pack has separate robot geometry.

| 角色或物件 / Feature | 来源和贡献 / Sources |
| --- | --- |
| 年糕 / Niangao | Unitree Go2 via [Newton Assets](https://github.com/newton-physics/newton-assets/tree/f8fb7abcbeba2318814a74f3eeb02780ad7925d6/unitree_go2) and [Isaac Lab](https://github.com/isaac-sim/IsaacLab) |
| 阿木 / Amu | Unitree G1 via the [Isaac Sim catalogue](https://docs.isaacsim.omniverse.nvidia.com/6.2.0/assets/usd_assets_robots_humanoid.html#unitree). We checked the geometry against [Unitree's robot description](https://github.com/unitreerobotics/unitree_ros/tree/743b282fe037feace1e4a4b7e3439fbbdb16c4b6/robots/g1_description). |
| 芝麻与小满 / Zhima and Xiaoman | iRobot [Create 3](https://github.com/iRobotEducation/create3_sim) and NTNU [ARL-Robot-1](https://github.com/ntnu-arl/robot_model). Model licenses for [Create 3](https://omniverse-content-production.s3-us-west-2.amazonaws.com/Assets/Isaac/6.2/Isaac/Robots/iRobot/Create3/LICENSE) and [ARL-Robot-1](https://omniverse-content-production.s3-us-west-2.amazonaws.com/Assets/Isaac/6.2/Isaac/Robots/NTNU/ARL-Robot-1/LICENSE). |
| 来来与回回 / Lailai and Huihui | Shenzhen Galbot Co., Ltd. supplied [Galbot G1](https://docs.isaacsim.omniverse.nvidia.com/6.2.0/assets/usd_assets_robots_mobile_manipulator.html#galbot) and the scanner housing adapted for Amu. [Model license](https://omniverse-content-production.s3-us-west-2.amazonaws.com/Assets/Isaac/6.2/Isaac/Robots/Galbot/galbot_g1/LICENSE). |
| 栖雪 / Qixue | Body and hands from [MakeHuman MPFB2](https://github.com/makehumancommunity/mpfb2) [asset data](https://github.com/makehumancommunity/mpfb2/blob/master/LICENSE.ASSETS.md) distributed with [Anny](https://github.com/naver/anny). Facial fitting used [Google GNM](https://github.com/google/GNM) and [GNM v4](https://www.kaggle.com/models/google/gnm-v4). |
| 持拍与发球的手 / Paddle and serve hand | Miodrag Sejic, [Godot XR Tools hand models](https://github.com/GodotVR/godot-xr-tools/tree/master/addons/godot-xr-tools/hands), [CC0](https://github.com/GodotVR/godot-xr-tools/blob/master/addons/godot-xr-tools/hands/License.md) |
| 车库 / Garage | [Abdul.Hannan](https://sketchfab.com/3d-models/bugatti-veyron-164-f5e9b76a11604276aacd468c8332f4ea) and [Panghu007](https://sketchfab.com/3d-models/bentley-continental-gt-hi-be0eef815fe5423f8b2ebd2906701e07), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Archive by Matt Deitke and collaborators via [Objaverse](https://huggingface.co/datasets/allenai/objaverse). |

感谢 [Poly Haven](https://polyhaven.com/license) 和 [ambientCG](https://docs.ambientcg.com/license/) 分享 CC0 素材。开发包的[材质清单](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/materials/manifest.json)逐项列出来源。

Source: Federal Office of Topography [swisstopo](https://www.swisstopo.admin.ch/en/terms-of-use-free-geodata-and-geoservices). The distant terrain uses cropped, rescaled and height-adjusted swissALTI3D and SWISSIMAGE data.

## 声音 / Sound

- 钢琴 / Piano　Alexander Holm, FLAC edition by kinwie, [Salamander Grand Piano](https://github.com/sfzinstruments/SalamanderGrandPiano/tree/3382bf9496bba2486f5ab0de55a264d1dfc38404), [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/).
- 吉他与贝斯 / Guitar and bass　[FreePats](https://github.com/freepats/electric-guitar-FSBS-direct) · [Karoryfer Samples](https://github.com/sfzinstruments/karoryfer.growlybass) · [Meta Creative Audio](https://github.com/facebookincubator/Meta-open-sound).
- 打击乐与管弦乐 / Percussion and orchestra　[Versilian Studios, Karoryfer Samples and Austin McMahon](https://github.com/sfzinstruments/virtuosity_drums) · [Sam Gossner and Versilian Studios](https://github.com/sgossner/VSCO-2-CE).
- 古筝 / Guzheng　[Pufermufin](https://freesound.org/people/Pufermufin/sounds/396868/) and [Chuhan Qiu](https://doi.org/10.5281/zenodo.10967527). The latter dataset is licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- 乒乓球 / Table tennis　el_boss shared the [paddle](https://freesound.org/people/el_boss/sounds/628635/) and [table](https://freesound.org/people/el_boss/sounds/628637/) recordings.

## 许可说明 / License notes

以上为项目致谢。素材、工具和运行库各有许可。Windows 版的 `CREDITS.txt`、`NOTICES.txt` 与 `Licenses/` 按来源保留作者、修改说明和适用条款。游戏使用 [Unreal Engine](https://www.unrealengine.com/eula/unrealengine)。开源代码的 [Apache-2.0](../LICENSE) 和 [NOTICE](../NOTICE) 适用于各自标明的内容。

The Windows archive carries source-specific notices and changes. Each upstream project retains its own terms. These acknowledgements imply no endorsement by any credited author or organisation.
