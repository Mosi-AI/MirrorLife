# 角色资产检查

游戏内的角色与用户提供的角色工程有不同的文件格式。先按文件种类选工具。

## 查看游戏已交付的内容

从仓库根目录运行下列命令，定位角色加载入口和资产清单。仅此步骤无需下载大文件。

```sh
git grep -n -e QixueR23.bin -e qixue-r23.zip -- Unreal/Source/Qilan/QilanR23.cpp tools/unreal-assets.json
```

R23 的[人物包](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/resolve/main/unreal/v0.2.1/qixue-r23.zip?download=true)可独立安装和核验。

```sh
python tools/unreal.py --pack qixue-r23
python tools/unreal.py --pack qixue-r23 --verify
```

安装后从 `Unreal/ThirdParty/qixue-r23/` 下的 `CAST.json` 核对 26 个部件、材质和发丝绑定。对照 `MOTION.md` 检查手腕、手指与琴键的坐标。[角色说明](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)和 `NOTICE.md` 列出各项来源及适用条款。轻量数据 v0.1.1 的 `residents` 示例仅提供琴房视角与站位。

完整项目按 [UE 工程说明](../../../../Unreal/README.md)获取和验证。与运行数据一起保留相应的许可文件。下面的检查工具面向外部制作素材，不解包游戏。

## 只读检查自带模型

使用 Python 3.10 或更新版本，从仓库根目录执行。示例使用 Git 默认忽略的 `build/model/` 存放本地模型。也可以直接指定仓库外的文件。检查过程无需联网。

```sh
python -I -B .agents/skills/mirrorlife-character/scripts/character.py scan ./build/model --deep
python -I -B .agents/skills/mirrorlife-character/scripts/character.py native ./build/model/base.humanoit
python -I -B .agents/skills/mirrorlife-character/scripts/character.py diff ./build/model/base.humanoit ./build/model/edited.humanoit
```

- `scan` 汇总文件分类和体积。加 `--deep` 比较内容摘要，适合核对素材是否变化。
- `native` 汇总原生工程中可读取的类别。先检查导出格式是否匹配。
- `diff` 报告两版参数分组的变化数量。它不会推断改动是否符合造型目标。

仅在自有或可信的稳定目录操作。检查脚本拒绝链接。原生工程可用单个 JSON 或含 `project.json` 和可选 `wardrobe.json` 的普通 ZIP。每份 JSON 上限 8 MiB，总叶节点上限 10 万，不支持 ZIP64。比较结果只涵盖这些参数文件，不含纹理内容或授权检查。对照外观时仍需在对应编辑器内打开模型，确认材质、骨骼和发丝是否随工程保存。

## Blender

在 Blender 中打开可信场景，用文本编辑器加载并运行 [blender_probe.py](../scripts/blender_probe.py)。用它核对场景的构成，再目检贴图路径与外部依赖。只分享必要的汇总结果，保留原始工程和版权文件。
