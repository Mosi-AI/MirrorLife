# MirrorLife

从仓库根目录运行命令。先看 [MirrorLife 开发指南](.agents/skills/mirrorlife/SKILL.md)，再按目标选择工具。支持 Skills 的助手可以直接使用下列名称。

| 想做什么 | Skill | 从哪里开始 |
| --- | --- | --- |
| 读场景、调整动作或提交代码 | [$mirrorlife](.agents/skills/mirrorlife/SKILL.md) | [Python 和 C++ 示例](docs/development.md) |
| 改别墅里的摆件、碰撞或玩法 | [$mirrorlife-unreal](.agents/skills/mirrorlife-unreal/SKILL.md) | [工程地图](docs/engine-map.md) |
| 比较房间的日照、灯具和反射 | [$mirrorlife-lighting](.agents/skills/mirrorlife-lighting/SKILL.md) | [同机位对照](.agents/skills/mirrorlife-lighting/references/review.md) |
| 检查影片原版栖雪或自带的模型 | [$mirrorlife-character](.agents/skills/mirrorlife-character/SKILL.md) | [角色资产检查](.agents/skills/mirrorlife-character/references/assets.md) |

## 第一次尝试

下面的任务可以在取得 [UE 工程资产](Unreal/README.md) 后进行。

> 将天台长桌上的 `EmberFork`（编号 26479）沿 X 正方向移动 1 厘米，偏航角增加 3 度。把摆放和碰撞一起导出到新目录，核对只改了这一把餐叉。保留原件，给出复现命令和验证结果。

只用源码也可以从 `python -B -m unittest discover -s tests/residents` 开始。保留已有改动。提交时排除下载的资产、缓存、本机路径、访问凭据和未经许可的材料。说明实际运行的检查及仍需实机验证的内容。
