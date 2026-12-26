---
name: mirrorlife
description: 在 MirrorLife 中定位公开源码、读取场景、编辑机器人动作或验证贡献。适合从项目需求选择 Python、C++ 示例或 Unreal 工程入口。
---

# MirrorLife 开发

先确认要交付的是一段动作、一份可编辑模型，还是游戏里的改动。从克隆的仓库根目录工作，查看已有修改，给派生文件选择新路径。

## 先跑最小示例

- **只检查代码**　用 Python 3.10 或更新版本执行 `python -B -m unittest discover -s tests/residents`。该测试使用小型样例，无需下载整栋住宅。
- **改机器人动作**　按[角色示例](../../../examples/residents/README.md)获取对应数据。用 `replay.py` 导出 CSV，改副本后通过 `--edited` 回读，再由 `stage.py --actor` 合成场景。核对时间、坐标单位和关节绑定。生成的 GLB 可独立查看，游戏仍从自己的运行数据加载动作。
- **做 C++ 实验**　查看[开发指南](../../../docs/development.md)和根目录的 `CMakeLists.txt`，只构建相关目标。若改了公共行为，补充最小回归样例并运行 CTest。
- **修改游戏**　转到 [MirrorLife Unreal](../mirrorlife-unreal/SKILL.md)。完整住宅的版本和依赖见 [UE 工程说明](../../../Unreal/README.md)。确认磁盘空间后再按需获取资产。
- **检查画面或模型**　比较[同机位光照](../mirrorlife-lighting/SKILL.md)，或检查[角色模型](../mirrorlife-character/SKILL.md)的材质、骨架和动作。只检查用户提供或项目公开的文件。

## 复验与提交

1. 记录输入版本和复现命令。修改共享数据格式时，检查读取器、写入器及对应示例。
2. 重新读取输出，确认预期对象发生变化，未涉及的对象及单位仍然一致。分别说明自动化测试、编辑器和游戏中亲眼验证过的结果。
3. 按[贡献说明](../../../CONTRIBUTING.md)复核差异。使用相对路径，去除报告和截图里的账户、连接信息及无关个人数据。保留适用的版权与许可声明。
