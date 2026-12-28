# my_engine

从 0 手写的 ECS 引擎内核。**只依赖 C++17 标准库**，不依赖 Piccolo、不依赖任何第三方库。

当前进度：**M0–M6 已完成**，M7 完成事件队列与层级父子关系（Entity / Sparse Set 组件池 / 查询 / 命令缓冲 / GameObject·Scene·Prefab / System 调度 / Engine 固定时间步主循环）。

## 构建与运行

```bash
# 方式一：CMake（Windows 默认生成 VS 工程；也可加 -G "MinGW Makefiles"）
cmake -S my_engine -B my_engine/build
cmake --build my_engine/build --config Debug
ctest --test-dir my_engine/build -C Debug --output-on-failure
./my_engine/build/Debug/mye_quickstart.exe   # 组件拼装 + Prefab 演示
./my_engine/build/Debug/mye_demo.exe         # 固定时间步 + System 优先级演示

# 方式二：g++ 一行直编（不需要 CMake）
g++ -std=c++17 -I my_engine/src \
    my_engine/src/ecs/world.cpp my_engine/src/scene/scene.cpp my_engine/src/engine/engine.cpp \
    my_engine/tests/test_main.cpp my_engine/tests/test_ecs.cpp my_engine/tests/test_scene.cpp \
    my_engine/tests/test_engine.cpp my_engine/tests/test_extras.cpp \
    -o mye_tests.exe && ./mye_tests.exe
```

> 注：MSVC 必须给目标加 `/utf-8`（已在 CMakeLists 里配好）。源码是 UTF-8 无 BOM，缺这个选项时中文注释会被按 GBK 解读，吞掉后面的代码字符导致 C7732 之类的诡异语法错误。

## 目录结构

```
my_engine/
├── CMakeLists.txt
├── src/
│   ├── core/
│   │   ├── type_id.h            # 编译期类型编号 TypeId<T>（无 RTTI）
│   │   └── event_queue.h        # 类型安全事件队列（std::any，发布/消费）
│   ├── ecs/
│   │   ├── entity.h             # EntityId = index(32) + generation(32)
│   │   ├── component_pool.h     # IComponentPool + SparseSet<T> 组件池
│   │   ├── world.h / world.cpp  # 实体表 + 组件池 + each 查询
│   │   └── command_buffer.h     # 延迟命令缓冲（遍历中安全改结构）
│   ├── scene/
│   │   ├── game_object.h        # GameObject 轻量句柄（链式 add/remove/get/destroy）
│   │   ├── scene.h / scene.cpp  # Scene：拥有 World，提供 GameObject 工厂与 each 查询
│   │   ├── prefab.h             # Prefab：组件模板，可反复实例化出独立副本
│   │   └── hierarchy.h          # Parent/Children 组件 + 层级工具（挂载/摘除/防环/销毁子树）
│   └── engine/
│       ├── system.h             # System 基类（onStart/onUpdate/onDestroy、启用开关）
│       ├── system_scheduler.h   # SystemScheduler：注册/优先级排序/生命周期
│       └── engine.h / engine.cpp # Engine：Scene + SystemScheduler + 固定时间步主循环
├── tests/
│   ├── test_main.cpp            # 测试入口
│   ├── test_framework.h         # 零依赖断言测试框架
│   ├── test_ecs.cpp             # ECS 内核 7 个用例：生命周期/复用/增删查/查询/命令缓冲/压力
│   ├── test_scene.cpp           # 场景层 5 个用例：句柄拼装/Prefab 实例化/命令缓冲联动
│   ├── test_engine.cpp          # 调度与主循环 7 个用例：优先级/生命周期/累加器/引擎关闭
│   └── test_extras.cpp          # 扩展 4 个用例：事件队列、层级父子关系
└── examples/
    ├── quickstart.cpp           # GameObject + Prefab 拼装 + 每帧 MovementSystem 演示
    └── demo.cpp                 # Engine 固定时间步 + Gravity/Movement/Lifetime System 演示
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

## 场景层（M4）：GameObject / Scene / Prefab

**GameObject 是实体的轻量句柄**，只保存 `World* + EntityId`，不拥有任何资源；拷贝只是复制句柄，实体销毁后所有副本 `isValid()` 都变 false：

```cpp
GameObject player = scene.createGameObject();
player.add(Position{ 0.f, 0.f }).add(Velocity{ 1.f, 0.f }).add(Health{ 100 }); // 链式拼装
player.get<Velocity>().vx = 5.f;
player.remove<Health>();
player.destroy();                                        // 幂等
```

**Scene 拥有一张 World**，是 `GameObject` 的工厂和查询入口，同时可经 `scene.world()` 拿到底层 World（配合 `CommandBuffer` 使用）：

```cpp
Scene scene;
auto go = scene.createGameObject();
scene.each<Position, Velocity>([&](GameObject go, Position& p, Velocity& v) { ... });
```

**Prefab 是组件模板**，`add` 的参数按值保存一份，每次 `instantiate` 拷贝出独立副本（修改实例不影响模板和其他实例）：

```cpp
Prefab bullet;
bullet.add(Position{ 3.f, 0.f }).add(Velocity{ 6.f, 0.f });
GameObject b1 = bullet.instantiate(scene);
GameObject b2 = bullet.instantiate(scene);   // b1、b2 的组件互不影响
```

约束：Scene 禁止拷贝/移动（否则 `GameObject` 里的 `World*` 会悬空）；Prefab 组件必须可拷贝（`static_assert` 检查）；遍历中不要直接增删或实例化（迭代锁会 assert），需销毁请用 `CommandBuffer` 记录后 `flush(scene.world())`。

## 调度层（M5）：System 与 SystemScheduler

**System 是行为的容器**：组件只存数据、GameObject 只是句柄，逻辑写在 System 里，通过 `world.each<Ts...>` 选出目标实体并改它们的组件。System 本身不保存实体状态，所以可被多个场景复用。

```cpp
class MovementSystem : public mye::System
{
public:
    void onUpdate(mye::World& world, float dt) override
    {
        world.each<Position, Velocity>([dt](mye::EntityId, Position& p, Velocity& v) {
            p.x += v.vx * dt;
            p.y += v.vy * dt;
        });
    }
};
```

**SystemScheduler** 负责注册、排序与生命周期：

```cpp
engine.scheduler().addSystemWithPriority<GravitySystem>(-10); // priority 小的先执行
engine.scheduler().addSystem<MovementSystem>();               // 默认优先级 0
engine.scheduler().addSystemWithPriority<LifetimeSystem>(10);
```

- 排序规则：`priority` 升序；相同 `priority` 按注册先后**稳定排序**；
- `start(world)` 按执行顺序调用 `onStart`；`update(world, dt)` 跳过被禁用的 System、按顺序调用 `onUpdate`；`shutdown(world)` 按执行顺序的**逆序**调用 `onDestroy`；
- 禁用接口 `system.setEnabled(false)` 只影响 `onUpdate`，生命周期回调照常；
- `scheduler.findSystem<T>()` 按类型查找；`start` 之后再 `addSystem` 的新 System 会立即补一次 `onStart`。

## 主循环（M6）：Engine 固定时间步

**Engine** 持有 `Scene` + `SystemScheduler`，提供确定性推进与实时累加器两种方式：

```cpp
mye::Engine engine(0.25f);            // 固定步长 0.25 秒
engine.scheduler().addSystem<MovementSystem>();
auto go = engine.scene().createGameObject();
go.add(Position{ 0, 0 }).add(Velocity{ 4, 0 });

engine.initialize();                  // 调用所有 System 的 onStart
engine.runFixed(3);                   // 连续 3 个固定步，每步 dt 恒为 0.25
engine.step();                        // 单步推进
engine.shutdown();                    // 逆序 onDestroy（析构也会自动调用）
```

- **固定时间步**：每个固定步里 System 拿到的 `dt` 永远是 `fixedDeltaTime`，与真实帧率无关；
- **累加器**：`engine.advanceFrame(frameDelta)` 把一帧真实耗时累加，凑够一个 `fixedDeltaTime` 就执行一步、余数留到下一帧，返回本帧步数；`runRealtime(seconds)` 用 `steady_clock` 测真实耗时后走同一逻辑；
- **防死亡螺旋**：单帧耗时超过 `maxFrameDelta`（默认 0.25s）会被截断，避免长时间卡顿后一口气补几百步；
- `frameCount()` 是已执行的固定步数，`elapsedTime()` 是模拟时间（`frameCount * fixedDeltaTime`）。

## 扩展（M7 部分）：事件队列与层级

**EventQueue**（`core/event_queue.h`）让系统通过事件解耦，不必互相持有引用：

```cpp
EventQueue events;
events.publish(DamageEvent{ 10, "player" });
events.publish(HealEvent{ 5 });

events.consume<DamageEvent>([&](DamageEvent& e) { /* 按发布顺序收到副本 */ });
// 其他类型事件保留；回调里新 publish 的事件留到下一次 consume 才会被消费
```

**层级父子关系**（`scene/hierarchy.h`）提供纯数据组件 `Parent{ EntityId }` / `Children{ std::vector<EntityId> }` 和自由函数：

```cpp
hierarchy::setParent(world, child, parent);  // 自动从旧父节点摘除；拒绝成环挂载
hierarchy::parentOf(world, child);            // 取父节点，没有则返回 kInvalidEntity
hierarchy::isAncestor(world, ancestor, node); // 沿父链判断祖先关系
hierarchy::clearParent(world, child);         // 解除父子关系
hierarchy::destroySubtree(world, root);       // 递归销毁整棵子树（先后代后根）
```

注意：通过 `setParent`/`clearParent`/`destroySubtree` 维护关系；绕过它们直接 `world.destroyEntity(child)` 会让父节点的 `Children` 里残留失效句柄（不会崩溃，但建议走层级接口清理）。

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
- [x] M4 GameObject / Scene 拼装层（游戏对象句柄薄封装、链式 `add<T>()`、模板化 Prefab）
- [x] M5 System 调度（生命周期 + 优先级；示例 Gravity/Movement/Lifetime System）
- [x] M6 主循环与 Demo（Engine 固定时间步 + 累加器 + `mye_demo`）
- [x] M7 部分：事件队列（EventQueue）、层级父子关系（Parent/Children + hierarchy 工具）
- [ ] M7 剩余（后续扩展）：序列化（需要组件注册/反射机制）、渲染/物理适配层
