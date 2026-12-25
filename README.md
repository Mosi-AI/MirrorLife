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

我们正在构建一个持续演化的数字世界，让人类参与其中，让机器人从经验中学习，让智能体自主安排生活。

RobotLife 的第一个世界是一栋住宅。我们希望玩家能走进厨房，和机器人一起准备早餐。研究者则能让同一个清晨重来上千次，观察不同的机器人如何应对同一次停电。

[![同一座住宅，从春日清晨到冬夜亮灯，点开观看 20 秒短片](docs/media/seasons-day.webp)](docs/media/seasons-day.mp4)

## 核心特点 · Key Features

### 01　Interactive World · 万物可交互

据团队估算，当前住宅原型中约 **80%** 的环境对象可以交互。你可以拿起一只水杯，按下电梯按钮，操作洗衣机、咖啡机和自动麻将桌，也可以在地下一层管理整栋住宅的水、电和燃气。

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/kitchen-motion.webp"><img src="docs/media/kitchen-motion.webp" width="100%" alt="一层厨房的提壶演示"></a></td>
    <td width="50%" align="center"><a href="docs/media/utility-motion.webp"><img src="docs/media/utility-motion.webp" width="100%" alt="地下一层的水电气总控"></a></td>
  </tr>
</table>

早餐的第一件事是烧水。机器人要走到灶台边，拿起水壶，到水槽前接水，再把壶放回去加热。换成泡茶或煮面，前几步依然用得上。这就是交互的**可组合性（Composability）**。同一组动作和设备，可以组合成许多不同的任务。

如果这时停电呢？在一次住宅仿真测试中，切断总电源后，增压泵停转，进水流量从 **7.32 升/分钟降至约 4.64 升/分钟**。水龙头开着，接满同一壶水却要等得更久。机器人得根据水位决定何时关水。

### 02　Physics-Based Simulation · 物理驱动的仿真

**把拍面再打开两度，这一球能过网吗？**

<p align="center">
  <a href="docs/media/site/rally.mp4"><img src="docs/media/rally-motion.webp" width="760" alt="两台机器人在地下二层隔网对打，点开观看乒乓球片段"></a>
</p>

接下旋球时，来球的旋转、触球瞬间的拍面角度和挥拍速度，连同球拍与球之间的碰撞和摩擦，共同决定回球的飞行轨迹。

我们想把这一回合变成一组可重复的实验。恢复到发球瞬间，固定来球的速度和旋转，只改变拍面角度，比较每次回球的落点。

这就是我们追求的**仿真可扩展性（Scalability）**。玩家在 VR 里接的一记球，可以在 GPU 上的多个训练环境里同时重现。实验规模变了，物理规则保持一致。

### 03　Embodied Agents · 共同生活的具身智能体

琴房里，数字人栖雪正在练琴。我们希望她能记得昨天弹错了哪一小节，也能在有人约她打球时，自己决定再练一遍，还是先去赴约。

<p align="center">
  <a href="docs/media/piano-motion.webp"><img src="docs/media/piano-motion.webp" width="760" alt="住宅原型中的数字人栖雪在琴房演奏，展示角色的手指与琴键动作"></a>
</p>

想象一下，约她打球的正是昨天输给你的机器人。你离开后，它翻看比赛记录，发现自己接下旋球时总把球打进网。于是它约栖雪陪练，试着往前挪半步，再调整手腕角度和挥拍速度。几天后你再发同样的球，它把球送回了你的反手位。

我们把这种能力称为**开放式演化（Open-Endedness）**。居民从过去的经历中产生新目标，也会因为彼此的选择改变计划。

> **你离开了游戏，但世界仍在继续。**

## 系统架构 · Architecture

当前住宅原型由 **Unreal Engine 5 和 C++** 驱动，负责场景渲染、环境变化、角色交互和设备状态管理。通过 **Pixel Streaming 2 和 WebRTC**，玩家可以在浏览器里实时操作远端运行的住宅。

[![RobotLife 住宅原型的浏览器连接与五层目标架构，动作向下传递，观测向上返回](docs/media/world-architecture.svg)](docs/media/world-architecture.svg)

在五层目标架构里，可以沿着一次接球看清动作和观测如何往返。

- **练什么？** 每个数字人和机器人都有独立的智能体运行环境（Agent Harness），可以接入不同的大语言模型。模型结合长期记忆确定目标、安排练习，还可以与其他居民商量练球时间。
- **怎么挥拍？** 视觉语言动作模型（VLA）与运动控制策略根据图像、触觉和关节状态，把接球意图转化为脚步和手腕的动作。
- **球落在哪里？** 物理仿真根据触球瞬间的状态计算回球轨迹。落点成为下一次决策的观测信息，玩家也能在画面中看到这一球的结果。

我们计划用 **OpenUSD** 描述资产、空间关系和物理属性，引入 **Newton** 与 **NVIDIA Warp** 加速动力学计算和并行仿真。每个自由度只由一个求解器更新，UE5 渲染和机器人训练读取同一份世界状态。

## 第一个世界 · The First World

住宅与庭院占地约 **1,687 ㎡**，地上两层、地下两层，五站电梯直达屋顶露台。一层的客餐厅向庭院敞开，二层留给卧室和书房。

[![同一机位拍下春日清晨、夏日正午、秋日傍晚和亮灯后的冬夜](docs/media/seasons-grid.webp)](docs/media/seasons.webp)

我们把四季排进了一天。春日清晨，草坪还在树荫里。夏日正午，阳光铺满小径。傍晚的斜阳照红了秋天的树冠，到了冬夜，屋檐下的灯照亮门前的雪。

<a id="tour"></a>

### 从平面图出发，沿 68 个视角参观

点开任意一张平面图，按编号查看各处实景。分层图按场景坐标绘制，家具和植被为示意。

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
<summary>查看建筑图 A-02　庭院总平面、南立面与二层平面</summary>

按图纸外轮廓计算，一层主体约 **240 ㎡**，二层约 **160 ㎡**。

<p align="center">
  <a href="docs/media/a-02.png"><img src="docs/media/a-02.png" width="760" alt="住宅建筑图 A-02，含庭院总平面、南立面与二层平面"></a>
</p>

</details>

### 走进客厅、卧室和书房

<table>
  <tr>
    <td width="50%" align="center"><a href="docs/media/lounge-motion.webp"><img src="docs/media/lounge-motion.webp" width="100%" alt="一层客厅靠窗的沙发、茶几与画作"></a></td>
    <td width="50%" align="center"><a href="docs/media/suite-motion.webp"><img src="docs/media/suite-motion.webp" width="100%" alt="二层主卧的落地窗、阅读椅和床头灯"></a></td>
  </tr>
</table>

二层的两间次卧都朝南。一间把望远镜放在窗边，另一间给画架留了一角。到了书房，在桌上的建筑沙盘里还能找到刚刚经过的庭院。

[![从左上起依次为放望远镜的次卧、画架旁的次卧、书房和住宅沙盘](docs/media/study-motion.webp)](docs/media/study-motion.webp)

### 地下二层的周末

可以约朋友打台球、下象棋、围坐打麻将。想安静一会儿，就去私人影院看场电影，或到茶席边坐坐。

[![地下二层四个视角，左上为私人影院，右上为自动麻将桌，左下为茶席，右下为台球室](docs/media/play-motion.webp)](docs/media/play-motion.webp)

走廊另一头是室内泳池。冬天庭院里的泳池结了冰，这里依然能游泳。

[![室内泳池上方的柔光顶与池畔起伏的石材墙面](docs/media/pool-motion.webp)](docs/media/pool-motion.webp)

## 人机交互 · Human–Robot Interaction

**要教机器人端稳一杯咖啡，你会怎么示范？**

在住宅原型里，我们把同一只杯子横移了约 **6.4 厘米**。慢慢移动时，一滴没洒。快速移动时，洒出了约 **24 毫升**。两次都把杯子送到了目标位置，结果却很不一样。

我们希望玩家能戴上 VR 头显，借助动作捕捉、力反馈手套或外骨骼设备遥操作机器人，示范手腕如何保持平稳、移到哪里开始减速。通过统一的观测与动作接口，研究者可以从杯子刚被拿起的时刻重新开始，换一副机械手或一套策略，比较耗时和洒出的水量。

## 现在可以体验什么 · Getting Started

| 想做什么 | 从这里开始 |
| --- | --- |
| 看短片 | [四季与昼夜 · 20 秒](docs/media/seasons-day.mp4) · [走进这个家](docs/media/residence.mp4) · [交互演示](docs/media/simulation.mp4) |
| 看机器人做任务 | [草坪上的四足机器人](docs/media/site/meadow.mp4) · [在厨房提壶](docs/media/site/kettle.mp4) · [乒乓球对打](docs/media/site/rally.mp4) |
| 在仓库里看房间 | 从[楼层平面图](#tour)选一个区域，点开图版查看原尺寸。 |
| 本地打开展示站 | 下载并解压仓库，保留目录结构，用浏览器打开 `docs/index.html`。 |
| 直接进入住宅导览 | 打开 `docs/house/index.html`，点选楼层和房间编号，用左右方向键切换视角，点击画面放大。 |

展示站和导览都可以离线打开，无需安装 UE5。导览展示预先渲染的视角，视频记录原型中的交互。浏览器实时操控需要连接运行中的 UE5 实例。

## 发展路线 · Roadmap

| 阶段 | 进展与目标 |
| --- | --- |
| 已完成 | 住宅原型、四季与昼夜变化、家用设备联动、浏览器实时交互，以及本仓库的 68 个视角导览。 |
| 开发中 | 完善物体接触、液体和织物的交互表现，验证角色动作与力反馈手套的设计。 |
| 下一步 | 统一观测与动作接口，支持不同机器人本体接入、历史状态恢复、强化学习与并行策略评测。 |
| 长期愿景 | 让世界时间独立于玩家的在线时间。居民积累记忆、建立关系，资源消耗、物资流通与天气变化持续影响每个人的选择。 |

## 资产与社区 · Assets & Community

我们把建造这栋住宅时反复用到的方法整理成了三套 Skill，随仓库提供。

- [RobotLife Dev](.agents/skills/robotlife-dev/SKILL.md)　划分模块边界，明确状态由谁更新，再用可复现的操作验证改动。
- [Afterlight](.agents/skills/afterlight/SKILL.md)　搭建可漫游的写实空间，用同机位对照检查光照、材质和空间尺度。
- [Humanoit Character](.agents/skills/humanoit-character/SKILL.md)　从定妆参考图出发，结合模型实渲、参考图修订和三维精修迭代角色。

<p><a href="https://huggingface.co/datasets/umiskky/RobotLife-Assets"><img src="docs/media/hf-logo.svg" width="22" height="22" align="absmiddle" alt="Hugging Face"> RobotLife 3D 资产库</a>　筹备中</p>

我们计划逐步开放制作工具、资产规范和仿真接口。欢迎带来一个房间、一种机器人，或一项值得反复测试的日常任务。描述它从什么状态开始、谁会参与、怎样才算做好，就能一起讨论怎样把它放进这个世界。

**住宅是起点。** 下一处可以是学校、医院或工厂。孩子每天走去上学，工厂生产的日用品送进家门，机器人陪老人去医院复诊。沿着这些生活轨迹，一栋栋建筑连成社区，最终连成一座城市。
