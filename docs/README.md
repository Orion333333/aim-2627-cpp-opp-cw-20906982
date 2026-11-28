# Operation and verification

本项目使用 C++17 标准库实现仓库拣货调度，核心库不依赖 ROS 或硬件。
以下命令默认从仓库根目录执行。标注为“预期”的输出是验收目标；
实际完成了哪些验证，以本文最后的验证状态为准。

## Build

本地环境需要支持 C++17 的编译器、CMake 3.16 或更新版本、Python 3。
在 Linux 或已配置工具链的终端运行：

```bash
cmake -S . -B build
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/public_tests
./build/core_demo
python3 tools/validate_structure.py
```

仓库提供的一键命令为 `tools/check.sh`，需要 Bash 环境。
预期公开测试输出 `PUBLIC 2/2`，结构检查输出 `Structure OK`。
Windows 的单配置构建通常使用 `./build/public_tests.exe`；
Visual Studio 等多配置构建需加 `--config Debug`，并从 `build/Debug/` 运行程序。
不要把已经用于某个编译器或生成器的 build 目录复用于另一种工具链。

`core_demo` 通过真实核心库执行五个业务事件，预期输出：

```text
AIM OOP CW2 1.0
ACCEPT O1 S1
ACCEPT O2 S2
REJECT O3
COMPLETE O1
REJECT O4
TRACE DISPATCH O1 S1
TRACE DISPATCH O2 S2
TRACE COMPLETE O1 S1
```

本地演示不连接 ROS，也不模拟 ROS 的 WAIT 控制消息。
所有派单与完成结果都由 Scheduler 的实际返回值产生。

## Debug output

```bash
./build/debug_task
```

题面给出的初始错误输出：

```text
S1 no -1 yes 0
```

修复后的预期输出：

```text
S1 no 5 yes 0
```

五个字段依次为 O1 的站点、O2 是否被接受、S2 剩余库存、O3 是否被接受、S1 剩余库存。
修复保留原类、公开接口、输出格式和首个空闲站即决策的控制流。

## Additional boundary verification

补充程序在 docs/edge_cases.cpp，不修改教师提供的 tests/ 和 CMakeLists.txt。
Linux 中可直接编译、运行七组检查：

```bash
c++ -std=c++17 -Wall -Wextra -Wpedantic -Iinclude \
  src/warehouse/domain.cpp src/dispatch/policy.cpp \
  src/dispatch/scheduler.cpp src/audit/trace.cpp src/app/cli.cpp \
  docs/edge_cases.cpp -o build/edge_cases
./build/edge_cases
```

预期输出：

```text
PASS legacy insufficient: S1=1 busy; S2=5 idle
PASS legacy exact stock: S1=0 busy
PASS legacy busy skip: O2->S2; S1=2; S2=3
EDGE CHECKS PASSED (7 groups)
```

程序遇到失败会输出 `EDGE CHECK FAILED: ...` 并返回非零状态。
它还验证错误订单、整数边界、批量订单顺序、策略并列规则、重复完成、
直接调用 Inventory 时的失败不变性、未知策略和 Trace 的精确内容。

## ROS 2 demo

Q2 的指定环境为 Ubuntu 24.04 + ROS 2 Jazzy，安装 ROS Base 即可，无需硬件。
在该环境中从仓库根目录执行：

```bash
source /opt/ros/jazzy/setup.bash
cd ros2_ws
colcon build --symlink-install
source install/setup.bash
ros2 launch warehouse_dispatch warehouse_demo.launch.py
```

包名是 `warehouse_dispatch`；节点名是 `warehouse_simulator` 和 `warehouse_dispatcher`。
`/warehouse_events` 与 `/dispatch_results` 的消息类型均为 `std_msgs/msg/String`。
模拟器每 300 ms 发布一个事件，调度节点复用核心库，初始 S1=3、S2=2，使用 priority。

| 输入事件 | 预期结果消息 |
|---|---|
| `ORDER O1 SKU-A 1` | `ACCEPT O1 S1` |
| `ORDER O2 SKU-A 1` | `ACCEPT O2 S2` |
| `ORDER O3 SKU-A 2` | `REJECT O3` |
| `COMPLETE O1` | `COMPLETE O1` |
| `ORDER O4 SKU-A 3` | `REJECT O4` |
| `WAIT 1` | `WAITED 1` |

日志可能有 ROS 时间戳和节点名前缀，表格列出的是业务消息正文。
需验证六条消息按顺序各出现一次、拒绝结果没有多余站点字段，
随后两个节点退出，launch 返回命令提示符。
为了单独查看话题消息，可在另一个已 source ROS 与工作区环境的终端中提前运行：

```bash
ros2 topic echo /dispatch_results
```

只启动一次完整演示，避免多个模拟器向同一话题发布重复事件。

## Failure notes

1. `cmake` 找不到：安装 CMake，并用 `cmake --version` 确认当前终端的 PATH。
   用 `c++ --version` 确认编译器能启动；本次环境的 MinGW 在启动时发生 DLL 重定位错误，
   这发生在编译源代码之前，不能据此判断源码已经通过或未通过编译。
2. `ros2` 或 `colcon` 找不到：先运行 `source /opt/ros/jazzy/setup.bash`，
   用 `command -v ros2` 和 `command -v colcon` 检查；若 colcon 未安装，
   在 Ubuntu 中安装 `python3-colcon-common-extensions` 后重试。
3. 找不到 `warehouse_dispatch` 包：确认在 ros2_ws 中完成 colcon 构建，
   再执行 `source install/setup.bash` 和 `ros2 pkg prefix warehouse_dispatch`。
4. 缺少消息或演示未结束：在启动前运行 `ros2 topic echo /dispatch_results`，
   用 `ros2 node list`、`ros2 topic info /warehouse_events --verbose` 检查发现与订阅，
   确认收到最后一条 WAIT；若进程残留，用 Ctrl+C 停止此次 launch 后重新排查。
5. 若 CMake 报 `Unknown CMake command ament_target_dependencies` 或 `ament_package`，
   检查模板的 ROS CMakeLists.txt 是否显式加载 ament_cmake。
   本次静态检查发现模板没有 `find_package(ament_cmake REQUIRED)`，
   但实际是否经依赖间接加载尚未在 Jazzy 验证。
   ros2_ws/ 不在修改白名单内，应向教师报告并确认允许的修订方式。
6. 公开 CI 的 Q2 汇总可能显示待完成：tools/summarize.py 搜索 `aim_oop_core`，
   但原始 ROS CMakeLists.txt 将共享源码库命名为 `warehouse_core`。
   结构检查脚本使用后一个名字；不要为了改变汇总状态修改受保护脚本或构建文件。

## Verification status — 2026-11-27

- 已执行 `python tools/validate_structure.py`，结果为 `Structure OK`。
- 已执行 `git diff --check`，没有空白错误；include/ 和 src/ 的实现 TODO 已清除。
- 使用本机 libclang 22.1.2 和 MinGW 标准库头文件，以 C++17 模式分析全部 10 个非 ROS
  C++ 编译单元（含公开测试与补充程序），结果为零错误、零警告。
  原始诊断保存于 docs/validation/clang-syntax-results.json；此检查没有生成目标文件或链接运行。
- 本次 Windows 会话未找到 CMake；现有 MinGW GCC 8.1.0 无法启动，报系统 DLL 重定位错误。
- 因此 CMake 构建、公开测试、本地演示、debug_task 和补充程序的原生执行尚未验证。
- WSL 尚未安装，本机没有可运行的 Ubuntu 24.04 + ROS 2 Jazzy 环境，Q2 尚未运行验证。
- Agent Session Commit v0.1.5 安装因网络访问受限而失败，正式会话归档仍待补齐。
- 不把预期输出或静态代码检查描述成实际运行通过。最终提交前必须补齐上述运行验证。
