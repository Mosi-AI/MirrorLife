# 一起来搭建 MirrorLife

第一次来，可以先在 [Issues](https://github.com/Mosi-AI/MirrorLife/issues) 里出一道生活题。例如，午睡时芝麻应该先打扫哪里？说说家里发生了什么、机器人该怎样做，以及你会怎么看出它做对了。中文和英文都欢迎。

### 从一个小改动开始

- **第一次做动作**　按照[厨房示例](README.md#quick-start)生成 `kitchen-tea.glb`。在第 4.1 秒检查阿木的手与壶柄，试着[调整轨迹](examples/residents/README.md)，附上同一时刻的前后对比。
- **第一次改住宅**　按照[工程说明](Unreal/README.md)打开 UE 5.9 工程，移动天台餐叉，验证摆放和碰撞一起改变。用 AI 助手时可以直接采用 [AGENTS.md](AGENTS.md) 里的任务。
- **遇到问题**　留下版本、房间、操作步骤、预期和实际表现。画面问题可补充显卡、画质档位与截图。在线试玩请注明浏览器和设备。分享前请隐去个人信息。

### 提交前怎样验证

在仓库根目录运行和改动相关的命令。下面两组离线测试只依赖 Python 3.10 以上版本的标准库。

```shell
python -m unittest discover -s tests/assets
python -m unittest discover -s tests/residents
```

修改 Skills 时，运行 `python -B -m unittest discover -s tests/skills`，核对命名、示例路径和导出报告。安装 Pillow 后也会检查图片元数据。提交前请人工看一遍截图里的文字和画面。

修改 UE 时，按[工程地图](docs/engine-map.md)找到对应机位和操作。修改物理示例时，使用 CMake 编译后运行 `ctest --test-dir build -C Release --output-on-failure`。

一次 Pull Request 解决一个具体问题。请写明如何复现、已经测过什么、哪些还没有验证。只提交相关源码、说明或补丁，保留素材来源与许可。请把下载的资源包、缓存、私人文件和访问凭据留在本机。

### Contributing in English

Describe one situation in the home and what you expect to happen. A short issue is enough to start. For a pull request, include reproduction steps, the checks you ran and any untested behavior. The [English guide](README.en.md) covers the kitchen example and the editable home. Please credit upstream work and keep downloaded assets, generated builds and credentials out of Git.
