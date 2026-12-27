# 别墅里的物理与生活

[返回项目](../README.md) · [English](inside.en.md)

下文记录住宅原型和场景实验。流量与洒水量是项目内部场景的观测，实际可下载的内容和复现步骤见[开发入口](../README.md#quick-start)。

## 从春晨到冬夜

住宅和庭院占地约 **1,687 ㎡**，地上、地下各两层，五站电梯直达屋顶露台。[打开在线住宅导览](https://mosi-ai.github.io/MirrorLife/house/)，同一扇窗从清晨看到入夜。

[![春晨到冬夜，观看 20 秒短片](media/preview/seasons-day.webp)](https://mosi-ai.github.io/MirrorLife/media/seasons-day.mp4)

<a id="tour" name="tour"></a>

<details>
<summary><strong>住宅导览</strong> · 6 个区域，68 个视角</summary>

[![同一机位拍下春日清晨、夏日正午、秋日傍晚和亮灯后的冬夜](media/preview/seasons-grid.webp)](media/seasons-grid.webp)

点击区域查看平面图和编号实景。家具与植被位置仅作示意。

| 区域 | 主要空间 | 动图 |
| --- | --- | --- |
| [庭院](house/garden.md) | 草坪、泳池与水景 | [四季](media/seasons-grid.webp) |
| [一层](house/ground.md) | 客餐厅、长辈套房与家政区 | [客厅](house/ground.md#lounge) |
| [二层](house/upper.md) | 卧室、书房与南廊 | [主卧](house/upper.md#suite) · [书房](house/upper.md#study) |
| [屋顶](house/roof.md) | 露天餐桌与观景区 | — |
| [B1](house/lower.md) | 车库、工坊与设备间 | [水电气](media/utility-motion.webp) |
| [B2](house/deep.md) | 运动、影音与休闲 | [影音](house/deep.md#play) · [泳池](house/deep.md#pool) |

📐 [建筑图 A-02 · 平面与南立面](media/a-02.png)　按图纸外轮廓计算，一层主体约 **240 ㎡**，二层约 **160 ㎡**。

</details>

## 停电之后，烧一壶水要多等多久？

据团队估算，住宅原型中约 **80%** 的环境对象可交互。提壶、接水、加热，这几个动作既能用来泡茶，也能用来准备早餐。

<table>
  <tr>
    <td width="50%" align="center"><a href="media/kitchen-motion.webp"><img src="media/preview/kitchen-motion.webp" width="100%" alt="机器人把铜壶放上灶台 · 4K 动图"></a></td>
    <td width="50%" align="center"><a href="media/utility-motion.webp"><img src="media/preview/utility-motion.webp" width="100%" alt="水电气总控 · 4K 动图"></a></td>
  </tr>
</table>

模拟停电时，地下的增压泵停转，进水流量从每分钟 **7.32 升** 降到 **4.64 升**。按这个流量估算，每接一升水，机器人要多等约 **4.7 秒**。



同一杯咖啡，横移 **6.4 厘米**。在住宅仿真中，慢慢移动一滴没洒，快速移动却洒出约 **24 毫升**。

我们希望玩家能用动作捕捉和力反馈手套示范如何稳住手腕。研究者可以回到拿起杯子的那一刻，换一套控制策略，比较耗时和洒出的水量。

## 同一个世界的运行方式

住宅原型由 **UE5 和 C++** 驱动，通过 Pixel Streaming 2 和 WebRTC 支持浏览器实时交互。我们的目标是让游戏与机器人训练共享世界状态和物理规则。

<details>
<summary>查看五层架构图</summary>

[![查看五层架构图 · 用户交互、智能体决策、感知与控制、物理仿真、世界状态](media/world-architecture.svg)](media/world-architecture.svg)

</details>

<details>
<summary>从练球计划到回球落点</summary>

我们计划为每位居民提供独立的 Agent Harness。大语言模型结合长期记忆安排练习。球一发出，视觉语言动作模型（VLA）和控制策略根据图像、触觉与关节状态调整步伐和拍面。物理引擎算出的落点，既是玩家看到的结果，也是机器人调整下一拍的依据。

我们计划用 OpenUSD 描述资产、空间关系和物理属性，用 Newton 与 NVIDIA Warp 加速动力学计算和并行仿真。每个自由度由一个求解器更新。

</details>

**昨天，你靠一记下旋球赢了机器人。几天后再上线，这一招还管用吗？** 今天的试玩版已经能让你上场。我们希望将来你离开之后，机器人也能复盘落点，约栖雪去地下球房练习。

<p align="center"><a href="https://mosi-ai.github.io/MirrorLife/media/site/rally.mp4"><img src="media/preview/rally-motion.webp" alt="机器人对打" width="49%"></a> <a href="https://mosi-ai.github.io/MirrorLife/media/piano-motion.webp"><img src="media/preview/piano-motion.webp" alt="琴房演奏" width="49%"></a></p>

试玩时按 `Shift + 2` 到琴房，和栖雪换手弹一段。[查看 R23 角色与演奏数据](https://huggingface.co/datasets/umiskky/MirrorLife-Assets/blob/main/characters/Qixue.md)。

## 发展路线 <sub>Roadmap</sub>

| 阶段 | 进展与目标 |
| --- | --- |
| 已完成 | 完整别墅 Windows 试玩版、浏览器实时交互、68 个视角的导览、独立 SDK 与首批开发资产。 |
| 开发中 | 改进物体接触、液体和织物仿真，验证角色动作和力反馈手套设计。 |
| 下一步 | 统一观测与动作接口，接入 VR 和外骨骼遥操作。支持状态恢复、不同机器人本体的并行训练与评测。 |
| 长期愿景 | 玩家离线后，居民继续生活。记忆、社会关系、天气和物资流通共同影响他们的选择。 |
