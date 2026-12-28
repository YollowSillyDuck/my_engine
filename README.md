# my_engine

从 0 手写的 ECS 引擎内核。**只依赖 C++17 标准库**，不依赖 Piccolo、不依赖任何第三方库。

当前进度：**M0–M3 已完成**（Entity 生命周期 / Sparse Set 组件池 / 多组件查询 / 延迟命令缓冲）。

## 构建与运行

```bash
# 方式一：CMake（Windows 默认生成 VS 工程；也可加 -G "MinGW Makefiles"）
cmake -S my_engine -B my_engine/build
cmake --build my_engine/build --config Debug
ctest --test-dir my_engine/build -C Debug --output-on-failure
./my_engine/build/Debug/mye_quickstart.exe

# 方式二：g++ 一行直编（不需要 CMake）
g++ -std=c++17 -I my_engine/src my_engine/src/ecs/world.cpp my_engine/tests/test_ecs.cpp -o mye_tests.exe && ./mye_tests.exe
```

> 注：MSVC 必须给目标加 `/utf-8`（已在 CMakeLists 里配好）。源码是 UTF-8 无 BOM，缺这个选项时中文注释会被按 GBK 解读，吞掉后面的代码字符导致 C7732 之类的诡异语法错误。

## 目录结构

```
my_engine/
├── CMakeLists.txt
├── src/
│   ├── core/type_id.h           # 编译期类型编号 TypeId<T>（无 RTTI）
│   └── ecs/
│       ├── entity.h             # EntityId = index(32) + generation(32)
│       ├── component_pool.h     # IComponentPool + SparseSet<T> 组件池
│       ├── world.h / world.cpp  # 实体表 + 组件池 + each 查询
│       └── command_buffer.h     # 延迟命令缓冲（遍历中安全改结构）
├── tests/
│   ├── test_framework.h         # 零依赖断言测试框架
│   └── test_ecs.cpp             # 7 个用例：生命周期/复用/增删查/查询/命令缓冲/压力
└── examples/quickstart.cpp      # 组件拼装 + 每帧 MovementSystem 演示
```

## 核心模型

**实体（Entity）只是一个 ID，不是对象**：`struct EntityId { uint32_t index; uint32_t generation; }`。
销毁实体时 `generation++`、槽位进 free list；下次复用该槽位时 generation 已不同，所以旧句柄 `isAlive()` 返回 false，不会误操作新实体。

**组件（Component）是纯数据结构体**：不需要继承基类：

```cpp
struct Position { float x, y; };
struct Velocity { float vx, vy; };
```

**存储（Sparse Set）**：每种组件一个池，三个数组：

| 数组 | 内容 | 作用 |
|---|---|---|
| `m_dense` | 紧凑的 `T` 数组 | 遍历时缓存友好 |
| `m_entities` | 与 dense 对齐的 EntityId | 由下标反查实体、校验 generation |
| `m_sparse` | `entity.index → dense 下标` | O(1) 定位 |

增删查都是 O(1)；删除用「末尾元素顶替被删位置」保持 dense 连续。

**查询（each）**：`world.each<Position, Velocity>([](EntityId e, Position& p, Velocity& v){ ... })`
算法：在涉及的组件池中挑**最小**的作为遍历基准，逐个检查其余组件是否存在（`(has<Ts>(e) && ...)` 折叠表达式）。

**结构变更安全**：`each` 期间 `m_iterationLock > 0`，此时直接 `emplace/remove/create/destroy` 会触发 assert。
需要边遍历边增删时用 `CommandBuffer` 记命令，遍历结束后 `flush`：

```cpp
CommandBuffer cmd;
world.each<Health>([&](EntityId e, Health& h) { if (h.hp <= 0) cmd.destroy(e); });
cmd.flush(world); // 每条命令执行前重新检查 isAlive，已死实体的后续 add/remove 自动跳过
```

## 与 Piccolo 的对比

| | Piccolo（GAMES104 引擎） | my_engine（本项目） |
|---|---|---|
| 实体的表示 | `GObject` 类，`shared_ptr` 管理 | 64 位 `EntityId` 纯数据句柄 |
| 组件的表示 | 继承 `Component` 虚基类 + 反射宏 | 纯结构体，无需基类、无虚函数 |
| 存储 | `vector<ReflectionPtr<Component>>` 每 GO 一份 | 全局按类型分池（Sparse Set），数据连续 |
| 驱动 | 每个 GO/Component 各自 `tick()` 虚调用 | System 按组件查询批量处理 |
| 定位 | 需要编辑器反射与序列化 | 先学清 ECS 内核，后续再补上层 |

## 路线图

- [x] M0 工程骨架（CMake / 静态库 / 测试目标）
- [x] M1 Entity/World 生命周期（generation 防悬挂、槽位复用）
- [x] M2 组件池（add/get/has/remove、任意组件拼装）
- [x] M3 each 查询 + CommandBuffer 延迟命令缓冲
- [ ] M4 GameObject / Scene 拼装层（游戏对象句柄薄封装、链式 `add<T>()`、材质化 Prefab）
- [ ] M5 System 调度（生命周期 + 优先级；示例 MovementSystem）
- [ ] M6 主循环与 Demo（Engine 固定时间步）
- [ ] M7 后续扩展（序列化、事件、层级 Transform、渲染适配层）
