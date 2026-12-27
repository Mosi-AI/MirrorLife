---
name: mirrorlife-character
description: 在 MirrorLife 中检查影片原版栖雪、用户提供的 Humanoit 或 Blender 资产、造型与动作，定位材质、骨骼、穿戴或演奏姿态问题。
---

# MirrorLife 角色制作

先确认目标是调整游戏中的已有角色、检查自带模型，还是制作新的可编辑角色。

- **影片原版栖雪**　从[工程地图](../../../docs/engine-map.md)的琴房条目进入 `QilanR23.cpp`。核对 `QilanR23Cast.inl` 的 26 个部件与演奏轨道、材质和发丝缓存。按 `Shift + 2` 到琴房，分别检查自动演奏、接管和恢复。
- **自带素材**　按[资产检查](references/assets.md)读取指定目录、Humanoit 工程或 Blender 场景。先确认文件归属、各部件许可和预期交付格式。保留可回退的原件。
- **新建角色**　先确定用途、镜头距离、风格和活动范围。按[从模型到场景](references/production.md)用简单姿势验证比例和朝向，再加入细节与动画。

## 按现象排查

| 要解决的问题 | 参考 |
| --- | --- |
| 坐姿穿模、手指离开琴键或衣料变形 | [姿势与穿戴](references/body-and-wardrobe.md) |
| 脸颈有色差、眼神偏移或眼镜反光 | [皮肤和五官](references/skin-and-face.md) |
| 发根漂浮、发束跳变或在远处消失 | [头发与发束](references/groom.md) |
| 参考图好看，换机位后不自然 | [参考与实渲](references/visual-iteration.md) |
| 要提交角色修改 | [验收清单](references/render-and-qa.md) |

交付时写明改动的模型和版本、测试过的动作范围、可复现步骤与尚待核实的许可。只把目标平台中实际运行的画面标作实机画面。
