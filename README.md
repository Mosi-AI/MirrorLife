<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/media/robotlife-on-dark.png">
    <img src="docs/media/robotlife.png" width="320" alt="RobotLife">
  </picture>
</p>

<p align="center"><strong>A Living World for Humans and Robots.</strong></p>
<p align="center">人类与机器人共同生活、学习和演化的世界</p>

<p align="center">
  <a href="docs/media/seasons-day.mp4"><img src="docs/media/nav/seasons.svg" alt="四季短片" width="132" height="50"></a><a href="#tour"><img src="docs/media/nav/walk.svg" alt="住宅导览" width="132" height="50"></a><a href="docs/media/residence.mp4"><img src="docs/media/nav/film.svg" alt="住宅短片" width="132" height="50"></a><a href="docs/media/simulation.mp4"><img src="docs/media/nav/activity.svg" alt="交互演示" width="132" height="50"></a>
</p>

**昨天，你靠一记下旋球赢了机器人。几天后再上线，这一招还管用吗？**

我们正在构建一个持续演化的世界，让人类参与其中，让机器人从经验中学习，让智能体自主安排生活。

第一站是一栋住宅。我们希望玩家能和机器人一起准备早餐，研究者能让同一个清晨重来上千次。

[![同一座住宅，从春日清晨到冬夜亮灯，点开观看 20 秒短片](docs/media/seasons-day.webp)](docs/media/seasons-day.mp4)

## <img src="docs/media/icons/features.svg" width="28" height="28" align="absmiddle" alt=""> 核心特点 <sub>Key Features</sub>

### <img src="docs/media/icons/touch.svg" width="25" height="25" align="absmiddle" alt=""> 万物可交互 <sub>Interactive World</sub>

据团队估算，住宅原型中约 **80%** 的环境对象可交互。提壶、接水、加热，这几个动作既能用来泡茶，也能用来准备早餐。

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/kitchen-motion.webp"><img src="docs/media/kitchen-motion.webp" width="100%" alt="一层厨房的提壶演示"></a></td>
    <td width="50%" align="center"><a href="docs/media/utility-motion.webp"><img src="docs/media/utility-motion.webp" width="100%" alt="地下一层的水电气总控"></a></td>
  </tr>
</table>

模拟停电时，地下的增压泵停转，进水流量从每分钟 **7.32 升** 降到 **4.64 升**。接满同一壶水，机器人得多等一会儿。

### <img src="docs/media/icons/physics.svg" width="25" height="25" align="absmiddle" alt=""> 物理仿真 <sub>Physics-Based Simulation</sub>

拍面再打开两度，能接住这记下旋球吗？我们希望玩家能在 VR 里试一拍，研究者能在 GPU 上并行测试上千种挥拍动作。

<p align="center">
  <a href="docs/media/site/rally.mp4"><img src="docs/media/rally-motion.webp" width="760" alt="两台机器人在地下二层隔网对打，点开观看乒乓球片段"></a>
</p>

### <img src="docs/media/icons/agent.svg" width="25" height="25" align="absmiddle" alt=""> 具身智能体 <sub>Embodied Agents</sub>

想象一下，你下线后，机器人复盘了昨天的比赛，约栖雪陪它练习接下旋球。栖雪答应了，但想先弹完昨天没练熟的那一小节。

<p align="center">
  <a href="docs/media/piano-motion.webp"><img src="docs/media/piano-motion.webp" width="760" alt="住宅原型中的数字人栖雪在琴房演奏，展示角色的手指与琴键动作"></a>
</p>

几天后你再发同样的球，它已经能把球送回你的反手位。**你离开了游戏，但世界仍在继续。**

## <img src="docs/media/icons/architecture.svg" width="28" height="28" align="absmiddle" alt=""> 系统架构 <sub>Architecture</sub>

住宅原型由 **UE5 和 C++** 驱动，通过 Pixel Streaming 2 和 WebRTC 支持浏览器实时交互。我们的目标是让游戏与机器人训练共享世界状态和物理规则。

[![RobotLife 住宅原型的浏览器连接与五层目标架构，动作向下传递，观测向上返回](docs/media/world-architecture.svg)](docs/media/world-architecture.svg)

<details>
<summary><img src="docs/media/icons/trajectory.svg" width="22" height="22" align="absmiddle" alt=""> 从练球计划到回球落点</summary>

我们计划为每位居民提供独立的 Agent Harness。大语言模型结合长期记忆安排练习。球一发出，视觉语言动作模型（VLA）和控制策略根据图像、触觉与关节状态调整步伐和拍面。物理引擎算出的落点，既是玩家看到的结果，也是机器人调整下一拍的依据。

我们计划用 OpenUSD 描述资产、空间关系和物理属性，用 Newton 与 NVIDIA Warp 加速动力学计算和并行仿真。每个自由度由一个求解器更新。

</details>

## <img src="docs/media/icons/home.svg" width="28" height="28" align="absmiddle" alt=""> 第一个世界 <sub>The First World</sub>

住宅和庭院占地约 **1,687 ㎡**，地上、地下各两层，五站电梯直达屋顶露台。同一座庭院，从春晨到冬夜。

[![同一机位拍下春日清晨、夏日正午、秋日傍晚和亮灯后的冬夜](docs/media/seasons-grid.webp)](docs/media/seasons.webp)

<a id="tour" name="tour"></a>

<details>
<summary><img src="docs/media/icons/map.svg" width="24" height="24" align="absmiddle" alt=""> <strong>住宅导览</strong> · 6 个区域，68 个视角</summary>

点开平面图，按编号查看实景。家具与植被位置仅作示意。

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/house/garden.md"><img src="docs/house/garden.svg" width="100%" alt="庭院平面图"></a><br><strong>庭院</strong><br>草坪、泳池与水景</td>
    <td width="50%" align="center"><a href="docs/house/ground.md"><img src="docs/house/ground.svg" width="100%" alt="一层平面图"></a><br><strong>一层</strong><br>客餐厅、长辈套房与家政区</td>
  </tr>
  <tr>
    <td width="50%" align="center"><a href="docs/house/upper.md"><img src="docs/house/upper.svg" width="100%" alt="二层平面图"></a><br><strong>二层</strong><br>卧室、书房与南廊</td>
    <td width="50%" align="center"><a href="docs/house/roof.md"><img src="docs/house/roof.svg" width="100%" alt="屋顶平面图"></a><br><strong>屋顶</strong><br>露天餐桌与观景区</td>
  </tr>
  <tr>
    <td width="50%" align="center"><a href="docs/house/lower.md"><img src="docs/house/lower.svg" width="100%" alt="地下一层平面图"></a><br><strong>地下一层</strong><br>车库、工坊与设备间</td>
    <td width="50%" align="center"><a href="docs/house/deep.md"><img src="docs/house/deep.svg" width="100%" alt="地下二层平面图"></a><br><strong>地下二层</strong><br>运动、影音与休闲</td>
  </tr>
</table>

<details>
<summary><img src="docs/media/icons/plan.svg" width="22" height="22" align="absmiddle" alt=""> 建筑图 A-02 · 平面与南立面</summary>

按图纸外轮廓计算，一层主体约 **240 ㎡**，二层约 **160 ㎡**。

<p align="center">
  <a href="docs/media/a-02.png"><img src="docs/media/a-02.png" width="760" alt="住宅建筑图 A-02，含庭院总平面、南立面与二层平面"></a>
</p>

</details>

### <img src="docs/media/icons/rooms.svg" width="25" height="25" align="absmiddle" alt=""> 从客厅到书房

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/lounge-motion.webp"><img src="docs/media/lounge-motion.webp" width="100%" alt="一层客厅靠窗的沙发、茶几与画作"></a></td>
    <td width="50%" align="center"><a href="docs/media/suite-motion.webp"><img src="docs/media/suite-motion.webp" width="100%" alt="二层主卧的落地窗、阅读椅和床头灯"></a></td>
  </tr>
</table>

两间次卧的窗边，一间架着望远镜，另一间摆着画架。书房的沙盘里，还有刚才经过的庭院。

[![从左上起依次为放望远镜的次卧、画架旁的次卧、书房和住宅沙盘](docs/media/study-motion.webp)](docs/media/study-motion.webp)

### <img src="docs/media/icons/play.svg" width="25" height="25" align="absmiddle" alt=""> 地下二层的周末

[![地下二层四个视角，左上为私人影院，右上为自动麻将桌，左下为茶席，右下为台球室](docs/media/play-motion.webp)](docs/media/play-motion.webp)

冬天庭院的泳池结了冰，走廊尽头的室内泳池依然开放。

[![室内泳池上方的柔光顶与池畔起伏的石材墙面](docs/media/pool-motion.webp)](docs/media/pool-motion.webp)

</details>

## <img src="docs/media/icons/interaction.svg" width="28" height="28" align="absmiddle" alt=""> 人机交互 <sub>HRI</sub>

同一杯咖啡，横移 **6.4 厘米**。在住宅仿真中，慢慢移动一滴没洒，快速移动却洒出约 **24 毫升**。

我们希望玩家能用动作捕捉和力反馈手套示范如何稳住手腕。研究者可以回到拿起杯子的那一刻，换一套控制策略，比较耗时和洒出的水量。

## <img src="docs/media/icons/start.svg" width="28" height="28" align="absmiddle" alt=""> 快速体验 <sub>Getting Started</sub>

下载并解压仓库后，用浏览器打开 `docs/index.html` 进入展示站，或打开 `docs/house/index.html` 直接看[住宅导览](#tour)。点击房间编号选景，按左右方向键切换，点击画面放大。

展示站和导览可离线使用。实时操控需要连接运行中的 UE5 实例。

**住宅短片**　[四季与昼夜 · 20 秒](docs/media/seasons-day.mp4) · [走进这个家](docs/media/residence.mp4) · [交互演示](docs/media/simulation.mp4)

**机器人演示**　[草坪上的四足机器人](docs/media/site/meadow.mp4) · [在厨房提壶](docs/media/site/kettle.mp4) · [乒乓球对打](docs/media/site/rally.mp4)

## <img src="docs/media/icons/roadmap.svg" width="28" height="28" align="absmiddle" alt=""> 发展路线 <sub>Roadmap</sub>

| 阶段 | 进展与目标 |
| --- | --- |
| 已完成 | 住宅原型、四季昼夜、家电联动、浏览器实时交互与 68 个视角导览。 |
| 开发中 | 改进物体接触、液体和织物仿真，验证角色动作和力反馈手套设计。 |
| 下一步 | 统一观测与动作接口，接入 VR 和外骨骼遥操作。支持状态恢复、不同机器人本体的并行训练与评测。 |
| 长期愿景 | 玩家离线后，居民继续生活。记忆、社会关系、天气和物资流通共同影响他们的选择。 |

## <img src="docs/media/icons/community.svg" width="28" height="28" align="absmiddle" alt=""> 资产与社区 <sub>Assets & Community</sub>

我们把开发经验整理成三套 Skill，涵盖[项目开发与验证](.agents/skills/robotlife-dev/SKILL.md)、[写实场景搭建](.agents/skills/afterlight/SKILL.md)和[数字人制作](.agents/skills/humanoit-character/SKILL.md)。后续将逐步开放制作工具、资产规范和仿真接口。

<p><a href="https://huggingface.co/datasets/umiskky/RobotLife-Assets"><img src="docs/media/hf-logo.svg" width="22" height="22" align="absmiddle" alt="Hugging Face"> RobotLife 3D 资产库</a>　筹备中</p>

**住宅是起点。** 欢迎带来一个房间、一种机器人，或一项值得反复测试的日常任务。从家到学校、医院和工厂，我们希望沿着居民的生活轨迹，一起建起社区和城市。
