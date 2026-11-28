# Design and debugging record

## Class responsibilities

| 命名空间 / 类 | 职责 | 边界 |
|---|---|---|
| warehouse::Order | 保存 ID、SKU 和正整数数量 | 单个订单由单个站点一次满足 |
| warehouse::PickStation | 保存站点 ID、库存、idle/busy、当前订单 | 由 Inventory 管理真实状态 |
| warehouse::Inventory | 注册、查询、筛选、预留、完成任务 | 不依赖 dispatch、app 或 ROS |
| dispatch::DispatchPolicy | 只读的多态选择接口 | 不拥有、不修改库存 |
| dispatch::Scheduler | 校验订单，协调候选筛选、策略、预留和审计 | 不对外暴露可写站点容器 |
| audit::Trace | 顺序保存成功事件 | 不决定订单合法性或派单规则 |
| app | SKU 规范化、ID 输入检查和程序入口 | 不实现库存扣减或机器人状态机 |

Inventory 用 std::map 按站点 ID 存储数据，查询结果和候选列表天然按字典序排列。
S1、S10、S2 的顺序就是字典序，不按后缀数字解释。
station() 返回 optional 的站点副本，stations() 和 available_for() 也返回副本，
调用者修改副本不能绕过 Inventory 改写真实库存。
注册重复 ID、非法 ID 或负库存时抛出 invalid_argument，已有状态保持不变。

reserve() 在检查数量、订单 ID、SKU、站点存在、空闲状态和足够库存后才修改状态。
先完成可能分配内存的订单字符串赋值，再扣减库存和设置 busy。
这是单线程业务状态转换，没有并发同步或持久化事务的含义。
finish() 只允许 busy 且订单 ID 精确匹配的站点完成任务，清空订单并置 idle，库存不返还。

输入工具与领域对象分别守住自身边界：app 为输入端提供清洗工具，
Inventory 自己校验直接调用，Scheduler 在尝试策略前校验订单。
SKU 规范化函数修剪首尾空白并转为大写；直接传给业务 API 的首尾空白 SKU 被拒绝，
调用者若需要清洗输入，应先显式调用 normalize_sku。
ID 不自动修剪，以免把不同输入悄悄当作同一标识。
仅限制空字符串和首尾空白，不自行增加题面未规定的正则格式。
SKU 是订单属性，不参与站点商品目录筛选。
字符分类先转 unsigned char，避免负 char 传给 cctype 函数引发未定义行为。

Scheduler 不拥有 Inventory 和 Trace，使用引用；因此它们的生命周期必须长于 Scheduler。
Scheduler 通过 unique_ptr 独占策略，构造时拒绝空指针。
inventory() 和 trace() 提供 const 引用，业务结果由 DispatchDecision 表达。
submit_all() 按输入顺序逐个调用 submit()，前一笔的状态会影响后一笔；失败不阻止后续订单。
策略若返回空值或非候选站点，Scheduler 会拒绝且不写入 Trace。

## Strategy choice

DispatchPolicy 有虚析构函数、name() 和 const select()，具体类封装在 policy.cpp 的匿名命名空间。
make_policy("priority") 和 make_policy("stock") 创建对应实现，未知名称抛出 invalid_argument。
更换策略只需更换传给 Scheduler 的对象，不修改 Scheduler 的算法。

| 策略 | 选择方式 | 并列 / 空列表 |
|---|---|---|
| priority | 选择已按 ID 排序的候选列表的首站 | 空列表返回 nullopt |
| stock | 选择当前库存最大的候选站 | 库存相同选字典序最小 ID；空列表返回 nullopt |

具体比较：初始 S1=2、S2=5，两站 idle，同一订单 O1/SKU-A/1。
priority 选择 S1，得到 S1=1、busy；stock 选择 S2，得到 S2=4、busy。
这两个比较应从各自独立的相同初始库存开始，不能在前一种策略已改变的库存上继续比较。
若再加入 S3=5，stock 仍选择 S2，体现库存并列时的字典序规则。
两种策略只接收候选副本的 const 引用，只有 Inventory::reserve 才能改变真实状态。

## Namespace boundaries

依赖方向：本地入口或 ROS 适配层调用 dispatch；dispatch 使用 warehouse 和 audit。
warehouse 独立保存领域数据，audit 独立保存事件；二者不反向调用 Scheduler。
app 的输入工具同样不依赖 ROS。

声明位于 include/ 的 .hpp，非内联实现位于 src/ 对应 .cpp。
所有给定公开类名、方法签名和 include guard 保持不变；头文件不使用 using namespace。
不合并源文件，不在头文件中塞入业务实现，不使用全局变量保存库存或审计状态。
辅助函数放在各自所属命名空间中的匿名命名空间，限制文件可见性。
debug::LegacyDispatcher 是题面给定的独立调试程序，保留其原有 debug 命名空间。

根 CMakeLists.txt 把五个业务源文件编译为 aim_oop_core，供本地入口和公开测试链接。
ROS 模板把同一组源文件编译为 warehouse_core 并链接到节点；虽然目标名不同，
复用的是同一套实现，不在节点另写库存或策略算法。
本次没有修改 tests/、tools/、.github/、任何 CMakeLists.txt、Problem.pdf 或 ros2_ws/。
模板的 ROS 构建与汇总命名问题列于运行文档，仍需在规定环境中核验。

## State transitions

| 操作 | 库存 | 机器人 | 当前订单 | Trace |
|---|---|---|---|---|
| 派单成功 O→S | S 扣 quantity，保持非负 | S: idle→busy | S 保存 O | 追加 DISPATCH O S |
| 完成成功 S/O | 不变，不返还 | S: busy→idle | S 清空 | 追加 COMPLETE O S |
| 派单失败 | 所有站不变 | 所有站不变 | 所有站不变 | 不变 |
| 重复完成 | 所有站不变 | 所有站不变 | 所有站不变 | 不变 |
| 错站、错订单或不存在的站点完成 | 所有站不变 | 所有站不变 | 所有站不变 | 不变 |

成功提交顺序：验证订单 → 获取合格候选 → 策略选择 → 检查选择属于候选 → reserve → 写审计。
合格候选须同时 idle 且 stock >= quantity；不跨站拆分订单，也不在选择策略之前预扣库存。
完成顺序：验证参数 → 精确查询 station_id → 检查 busy → 核对 order_id → finish → 写审计。
complete 失败填写 failure_reason，成功清空它，防止调用者误用上次失败信息。
Trace 精确采用 `DISPATCH O S` 和 `COMPLETE O S`，按插入顺序保存，仅由成功路径追加。
任务拒绝不触发成功审计；Trace 的事件副本也不能被外部修改以影响内部记录。

## Debugging evidence

### Reproduction and original output

原始模板版本：fdb1def（Initial commit）。本次没有创建 Git commit 或推送。
由于本次编译器启动失败，以下初始输出引用题面第 10 页，**不是本次运行生成的日志**：

```text
S1 no -1 yes 0
```

复现场景：初始 S1=3、S2=5；提交 O1/2，提交 O2/6，完成 O1，再提交 O3/1。
O1 占用 S1，库存变 1；O2 跳过 busy 的 S1，考察空闲 S2。
旧实现先做 `item.second -= quantity`，使 S2 从 5 变成 -1，随后才返回库存不足。
因此失败的 O2 污染了 S2 库存，违反失败无副作用和库存非负不变量。

### Repair

修复前的关键逻辑：

```cpp
item.second -= quantity;
if (item.second < 0) {
    return {false, "", "insufficient stock"};
}
```

修复后，进入循环前先拒绝 quantity <= 0，选到首个空闲站后：

```cpp
if (item.second < quantity) {
    return {false, "", "insufficient stock"};
}
item.second -= quantity;
```

只有检查通过后才设置 busy 和当前订单。
保留首个空闲站库存不足立即拒绝的语义，不继续寻找后续站，避免把 Q4 改成 Q1 的候选筛选。
现有公开方法、类结构和五字段输出均保留。
修复后的验收目标是 `S1 no 5 yes 0`；本次尚未原生执行该程序，不标记为实际通过。

### Boundary verification records

验证程序：docs/edge_cases.cpp；可复制编译命令见 docs/README.md。
每项都有可执行断言。当前环境未能启动编译器，实际结果如实记为“未执行”。

| 检查 | 独立初始状态与输入 | 预期结果 | 本次实际结果 |
|---|---|---|---|
| 库存不足 | S1=3/S2=5；O1/2 后 O2/6 | O2 拒绝；S1=1 busy，S2=5 idle | 未执行：编译器启动失败 |
| 库存恰好足够 | S1=2/S2=5；O1/2 | 接受到 S1；S1=0 busy | 未执行：同上 |
| 忙碌站跳过 | S1=3/S2=5；O1/1 后 O2/2 | O2 到 S2；S1=2，S2=3 | 未执行：同上 |
| 非法数量 | S1=3/S2=5；数量依次 0、-1、INT_MIN | 均拒绝；库存、busy 状态不变 | 未执行：同上 |
| 首空闲站不足 | S1=0/S2=5；O1/1 | 立即拒绝；不选择 S2 | 未执行：同上 |
| 失败后继续提交 | 固定题面场景 | O3 成功，最终 S1=0、S2=5 | 未执行：同上 |

补充程序还覆盖：注册无副作用、候选字典序、策略差异与并列、精确完成匹配、
重复完成不写审计、批量处理顺序、空策略、非候选策略返回值、数量上限和输入清洗。
断言失败时返回非零退出码，不能只凭输出包含 PASS 片段判定整体成功。

### Checks actually performed

2026-11-27 在 Windows 工作副本执行：

```text
python tools/validate_structure.py
Structure OK
```

`git diff --check` 无错误，核心源文件无残留实现 TODO。
本机可通过 Python ctypes 加载 libclang 22.1.2，因此另用 Clang 的解析接口，
以 `-std=c++17 -Wall -Wextra -Wpedantic` 和 MinGW 标准库头文件检查 10 个非 ROS 编译单元。
所有单元均零错误、零警告，覆盖 8 个 src/ 源文件、公开测试和补充验证程序。
原始诊断与参数位于 docs/validation/clang-syntax-results.json。
这证明当前源文件通过该解析环境的语法与类型检查，不等同于 GCC/CMake 构建、链接或运行通过。
尝试用现有 MinGW g++ 编译原始 Q4 时，进程启动即报系统 DLL 重定位错误，未生成可执行文件。
CMake 未安装；尝试安装 CMake 和 agent-session-commit 时，网络连接被当前环境拒绝。
这些环境失败不证明程序正确，也不证明源码编译失败。
尚未获得公开测试、补充测试、调试程序、核心演示及 ROS 演示的原生运行结果。

### Before submission

在可运行 C++17/CMake 的环境完成运行文档的所有本地命令，
把上表“实际结果”替换为真实输出；若失败，应先修复实现并重测相关用例。
在 Ubuntu 24.04 + ROS 2 Jazzy 完成六事件演示，核对输出和自动退出。
补齐真实 Agent Session Commit v0.1.5 归档与 AI 声明后，
检查 Git 仅修改白名单路径，再提交 main 并检查远端 CI。
不能将当前状态作为全部验收已通过的最终提交。
