#include "ecs/command_buffer.h"
#include "ecs/world.h"

#include "test_framework.h"

#include <string>
#include <vector>

using namespace mye;

// ---------------- 测试用组件（纯数据结构体，不继承任何基类） ----------------
namespace
{
    struct Position
    {
        float x = 0.f;
        float y = 0.f;
    };

    struct Velocity
    {
        float vx = 0.f;
        float vy = 0.f;
    };

    struct Health
    {
        int hp = 100;
    };

    struct Name
    {
        std::string value;
    };
} // namespace

// ---------------- M1：实体生命周期 ----------------
MYE_TEST(test_entity_lifecycle)
{
    World world;
    MYE_EXPECT(world.entityCount() == 0);
    MYE_EXPECT(!world.isAlive(kInvalidEntity));

    EntityId a = world.createEntity();
    EntityId b = world.createEntity();
    MYE_EXPECT(a.isValid());
    MYE_EXPECT(b.isValid());
    MYE_EXPECT(a != b);
    MYE_EXPECT(world.isAlive(a));
    MYE_EXPECT(world.isAlive(b));
    MYE_EXPECT(world.entityCount() == 2);

    world.destroyEntity(a);
    MYE_EXPECT(!world.isAlive(a));
    MYE_EXPECT(world.isAlive(b));
    MYE_EXPECT(world.entityCount() == 1);

    // 槽位复用：index 相同，generation 递增
    EntityId c = world.createEntity();
    MYE_EXPECT(c.index == a.index);
    MYE_EXPECT(c.generation != a.generation);
    MYE_EXPECT(c != a);
    MYE_EXPECT(world.isAlive(c));
    MYE_EXPECT(!world.isAlive(a));

    // 重复销毁旧句柄：无副作用，不影响复用槽位的新实体
    world.destroyEntity(a);
    MYE_EXPECT(world.isAlive(c));
    MYE_EXPECT(world.entityCount() == 2);

    // 销毁同一个活句柄两次
    world.destroyEntity(c);
    world.destroyEntity(c);
    MYE_EXPECT(!world.isAlive(c));
    MYE_EXPECT(world.entityCount() == 1);
}

MYE_TEST(test_generation_reuse_no_stale_access)
{
    World world;

    EntityId first = world.createEntity();
    world.add<Position>(first, Position{ 1.f, 1.f });
    world.destroyEntity(first);

    // 反复复用同一个槽位：旧句柄永远失效，新实体永远不继承旧组件
    for (int i = 0; i < 100; ++i)
    {
        EntityId e = world.createEntity();
        MYE_EXPECT(e.index == first.index);
        MYE_EXPECT(e != first);
        MYE_EXPECT(!world.isAlive(first));
        MYE_EXPECT(!world.has<Position>(e));
        MYE_EXPECT(world.tryGet<Position>(e) == nullptr);
        MYE_EXPECT(world.entityCount() == 1);
        world.destroyEntity(e);
    }
}

// ---------------- M2：组件增删查 + Sparse Set ----------------
MYE_TEST(test_component_add_get_remove)
{
    World    world;
    EntityId e = world.createEntity();

    MYE_EXPECT(!world.has<Position>(e));
    MYE_EXPECT(world.tryGet<Position>(e) == nullptr);
    MYE_EXPECT(world.componentCount<Position>() == 0);

    Position& p = world.add<Position>(e, Position{ 1.f, 2.f });
    MYE_EXPECT(world.has<Position>(e));
    MYE_EXPECT(world.tryGet<Position>(e) == &p);
    MYE_EXPECT(world.get<Position>(e).x == 1.f);
    MYE_EXPECT(world.get<Position>(e).y == 2.f);
    MYE_EXPECT(world.componentCount<Position>() == 1);

    // 通过引用直接修改
    p.x = 10.f;
    MYE_EXPECT(world.get<Position>(e).x == 10.f);

    // 同一实体可拼装多种组件，互不干扰
    world.add<Velocity>(e, Velocity{ 3.f, 4.f });
    MYE_EXPECT(world.has<Position>(e));
    MYE_EXPECT(world.has<Velocity>(e));
    MYE_EXPECT(world.get<Velocity>(e).vx == 3.f);

    // 重复添加同一组件 = 覆盖（不新增条目）
    world.add<Position>(e, Position{ 7.f, 8.f });
    MYE_EXPECT(world.get<Position>(e).x == 7.f);
    MYE_EXPECT(world.get<Position>(e).y == 8.f);
    MYE_EXPECT(world.componentCount<Position>() == 1);

    // 删除一个组件不影响另一个
    MYE_EXPECT(world.remove<Position>(e));
    MYE_EXPECT(!world.has<Position>(e));
    MYE_EXPECT(world.has<Velocity>(e));
    MYE_EXPECT(world.componentCount<Position>() == 0);
    MYE_EXPECT(world.remove<Position>(e) == false); // 再次删除返回 false

    MYE_EXPECT(world.remove<Velocity>(e));
    MYE_EXPECT(world.componentCount<Velocity>() == 0);

    // 非平凡类型（含 std::string）：随池搬运/交换正常工作
    EntityId n = world.createEntity();
    world.add<Name>(n, Name{ "player" });
    MYE_EXPECT(world.get<Name>(n).value == "player");
    world.add<Name>(n, Name{ "hero" });
    MYE_EXPECT(world.get<Name>(n).value == "hero");
    MYE_EXPECT(world.remove<Name>(n));
    MYE_EXPECT(!world.has<Name>(n));

    // 对从未添加过组件的实体删除组件：安全返回 false
    EntityId bare = world.createEntity();
    MYE_EXPECT(world.remove<Health>(bare) == false);
    MYE_EXPECT(world.has<Health>(bare) == false);
}

MYE_TEST(test_sparse_set_swap_remove_and_destroy)
{
    World                 world;
    std::vector<EntityId> es;
    for (int i = 0; i < 5; ++i)
    {
        EntityId e = world.createEntity();
        world.add<Position>(e, Position{ static_cast<float>(i), 0.f });
        es.push_back(e);
    }
    MYE_EXPECT(world.componentCount<Position>() == 5);

    // 删除中间两个：验证末尾元素顶替后，剩余实体的数据/索引依然正确
    MYE_EXPECT(world.remove<Position>(es[1]));
    MYE_EXPECT(world.remove<Position>(es[3]));
    MYE_EXPECT(world.componentCount<Position>() == 3);

    const int remain[] = { 0, 2, 4 };
    for (int i : remain)
    {
        MYE_EXPECT(world.has<Position>(es[i]));
        MYE_EXPECT(world.get<Position>(es[i]).x == static_cast<float>(i));
    }
    const int removed[] = { 1, 3 };
    for (int i : removed)
    {
        MYE_EXPECT(!world.has<Position>(es[i]));
        MYE_EXPECT(world.tryGet<Position>(es[i]) == nullptr);
    }

    // 池稀疏表扩容后再添加
    EntityId extra = world.createEntity();
    world.add<Position>(extra, Position{ 9.f, 0.f });
    MYE_EXPECT(world.get<Position>(extra).x == 9.f);
    MYE_EXPECT(world.componentCount<Position>() == 4);

    // 销毁实体：它名下的所有组件一起移除
    world.add<Health>(es[0], Health{ 50 });
    world.destroyEntity(es[0]);
    MYE_EXPECT(!world.isAlive(es[0]));
    MYE_EXPECT(!world.has<Position>(es[0]));
    MYE_EXPECT(!world.has<Health>(es[0]));
    MYE_EXPECT(world.componentCount<Position>() == 3);
    MYE_EXPECT(world.componentCount<Health>() == 0);

    // 槽位复用后，新实体不携带旧组件
    EntityId reused = world.createEntity();
    MYE_EXPECT(reused.index == es[0].index);
    MYE_EXPECT(reused.generation != es[0].generation);
    MYE_EXPECT(world.isAlive(reused));
    MYE_EXPECT(!world.has<Position>(reused));

    world.destroyEntity(es[2]);
    world.destroyEntity(es[4]);
    world.destroyEntity(extra);
    MYE_EXPECT(world.componentCount<Position>() == 0);
    // es[1]、es[3] 只是被移除了组件并未销毁，与 reused 一起存活
    MYE_EXPECT(world.entityCount() == 3);
    MYE_EXPECT(world.isAlive(es[1]) && world.isAlive(es[3]) && world.isAlive(reused));
    MYE_EXPECT(!world.isAlive(es[2]) && !world.isAlive(es[4]) && !world.isAlive(extra));
}

// ---------------- M3：多组件查询 each ----------------
MYE_TEST(test_query_each)
{
    World world;

    // a：只有 Position
    EntityId a = world.createEntity();
    world.add<Position>(a, Position{ 1.f, 0.f });

    // b：Position + Velocity
    EntityId b = world.createEntity();
    world.add<Position>(b, Position{ 2.f, 0.f });
    world.add<Velocity>(b, Velocity{ 10.f, 0.f });

    // c：只有 Velocity
    EntityId c = world.createEntity();
    world.add<Velocity>(c, Velocity{ 20.f, 0.f });

    // d：Position + Velocity + Health
    EntityId d = world.createEntity();
    world.add<Position>(d, Position{ 4.f, 0.f });
    world.add<Velocity>(d, Velocity{ 40.f, 0.f });
    world.add<Health>(d, Health{ 50 });

    // 查询 Position + Velocity：只命中 b 和 d，且回调内对组件的修改写回池中
    int visited = 0;
    world.each<Position, Velocity>([&](EntityId e, Position& p, Velocity& v) {
        ++visited;
        MYE_EXPECT(e == b || e == d);
        p.x += v.vx;
    });
    MYE_EXPECT(visited == 2);
    MYE_EXPECT(world.get<Position>(b).x == 12.f);
    MYE_EXPECT(world.get<Position>(d).x == 44.f);
    MYE_EXPECT(world.get<Position>(a).x == 1.f); // 没有 Velocity 的实体不受影响

    // 三组件查询：只命中 d
    int visited3 = 0;
    world.each<Position, Velocity, Health>([&](EntityId e, Position&, Velocity&, Health& h) {
        ++visited3;
        MYE_EXPECT(e == d);
        h.hp -= 10;
    });
    MYE_EXPECT(visited3 == 1);
    MYE_EXPECT(world.get<Health>(d).hp == 40);

    // 单组件查询：应为 3 个（a、b、d）
    int visitedPos = 0;
    world.each<Position>([&](EntityId, Position&) { ++visitedPos; });
    MYE_EXPECT(visitedPos == 3);

    // 包含从未添加过的组件类型：查询结果为空，不崩溃
    int visitedNone = 0;
    world.each<Position, Name>([&](EntityId, Position&, Name&) { ++visitedNone; });
    MYE_EXPECT(visitedNone == 0);

    // 空世界
    World empty;
    int   visitedEmpty = 0;
    empty.each<Position, Velocity>([&](EntityId, Position&, Velocity&) { ++visitedEmpty; });
    MYE_EXPECT(visitedEmpty == 0);

    // 迭代锁：each 期间 isIterating() 为 true，结束后恢复
    bool lockedDuring = false;
    world.each<Position>([&](EntityId, Position&) {
        lockedDuring = world.isIterating();
        // 嵌套查询也应当被允许（只读）
        int nested = 0;
        world.each<Health>([&](EntityId, Health&) { ++nested; });
    });
    MYE_EXPECT(lockedDuring);
    MYE_EXPECT(!world.isIterating());
}

// ---------------- M3：延迟命令缓冲 ----------------
MYE_TEST(test_command_buffer)
{
    World world;

    EntityId a = world.createEntity();
    world.add<Position>(a, Position{ 0.f, 0.f });
    world.add<Velocity>(a, Velocity{ 1.f, 1.f });

    EntityId b = world.createEntity();
    world.add<Position>(b, Position{ 5.f, 5.f });

    EntityId c = world.createEntity();
    world.add<Position>(c, Position{ 9.f, 9.f });

    // 在遍历中只记录命令，不直接改结构
    CommandBuffer cmd;
    world.each<Position>([&](EntityId e, Position&) {
        if (e == a)
        {
            cmd.remove<Velocity>(e);
            cmd.emplace<Health>(e);               // 默认构造 Health{100}
            cmd.add<Health>(e, Health{ 42 });     // 随后覆盖为 42
            cmd.add<Name>(e, Name{ "hero" });
        }
        if (e == b)
        {
            cmd.destroy(e);
        }
        if (e == c)
        {
            cmd.destroy(e);
            cmd.add<Health>(c, Health{ 7 });      // 对已销毁实体的 add 应被跳过
        }
    });

    // flush 之前：结构完全没变
    MYE_EXPECT(cmd.size() == 7);
    MYE_EXPECT(world.isAlive(b));
    MYE_EXPECT(world.isAlive(c));
    MYE_EXPECT(world.has<Velocity>(a));
    MYE_EXPECT(!world.has<Health>(a));
    MYE_EXPECT(!world.has<Name>(a));

    cmd.flush(world);
    MYE_EXPECT(cmd.empty());

    // a：Velocity 被删、Health 先默认构造后覆盖为 42、Name 已添加
    MYE_EXPECT(world.isAlive(a));
    MYE_EXPECT(!world.has<Velocity>(a));
    MYE_EXPECT(world.has<Position>(a));
    MYE_EXPECT(world.has<Health>(a));
    MYE_EXPECT(world.get<Health>(a).hp == 42);
    MYE_EXPECT(world.has<Name>(a));
    MYE_EXPECT(world.get<Name>(a).value == "hero");

    // b：已销毁，组件清空
    MYE_EXPECT(!world.isAlive(b));
    MYE_EXPECT(!world.has<Position>(b));

    // c：先销毁后 add → add 被跳过
    MYE_EXPECT(!world.isAlive(c));
    MYE_EXPECT(!world.has<Health>(c));

    MYE_EXPECT(world.entityCount() == 1);

    // clear() 丢弃未提交命令
    CommandBuffer discarded;
    discarded.destroy(a);
    MYE_EXPECT(!discarded.empty());
    discarded.clear();
    MYE_EXPECT(discarded.empty());
    MYE_EXPECT(world.isAlive(a));

    // 遍历中销毁其余所有实体，再 flush
    CommandBuffer killAll;
    world.each<Position>([&](EntityId e, Position&) { killAll.destroy(e); });
    killAll.flush(world);
    MYE_EXPECT(world.entityCount() == 0);
    MYE_EXPECT(world.componentCount<Position>() == 0);
}

// ---------------- 压力测试：大量实体 + 随机增删销毁 ----------------
MYE_TEST(test_stress_many_entities)
{
    World                 world;
    std::vector<EntityId> ids;
    const int             kCount = 2000;
    ids.reserve(kCount);

    for (int i = 0; i < kCount; ++i)
    {
        EntityId e = world.createEntity();
        world.add<Position>(e, Position{ static_cast<float>(i), 0.f });
        if (i % 2 == 0)
        {
            world.add<Velocity>(e, Velocity{ 1.f, 0.f });
        }
        if (i % 3 == 0)
        {
            world.add<Health>(e, Health{ 100 });
        }
        ids.push_back(e);
    }

    MYE_EXPECT(world.entityCount() == 2000u);
    MYE_EXPECT(world.componentCount<Position>() == 2000u);
    MYE_EXPECT(world.componentCount<Velocity>() == 1000u);
    MYE_EXPECT(world.componentCount<Health>() == 667u);

    // 2000 个实体里，Position + Velocity 的正好 1000 个
    int visited = 0;
    world.each<Position, Velocity>([&](EntityId, Position& p, Velocity& v) {
        p.x += v.vx;
        ++visited;
    });
    MYE_EXPECT(visited == 1000);

    // 销毁下标为 4 的倍数的 500 个实体
    for (int i = 0; i < kCount; i += 4)
    {
        world.destroyEntity(ids[i]);
    }
    MYE_EXPECT(world.entityCount() == 1500u);
    MYE_EXPECT(world.componentCount<Position>() == 1500u);
    MYE_EXPECT(world.componentCount<Health>() == 500u);

    // 剩余同时拥有 Position + Velocity 的：偶数且不是 4 的倍数 → 500 个
    int visitedAfter = 0;
    world.each<Position, Velocity>([&](EntityId e, Position&, Velocity&) {
        MYE_EXPECT(world.isAlive(e));
        ++visitedAfter;
    });
    MYE_EXPECT(visitedAfter == 500);

    // 回收的空闲槽位被新实体复用，总数回到 2000
    for (int i = 0; i < 500; ++i)
    {
        EntityId e = world.createEntity();
        MYE_EXPECT(!world.has<Position>(e));
        world.add<Position>(e, Position{ -1.f, -1.f });
    }
    MYE_EXPECT(world.entityCount() == 2000u);
    MYE_EXPECT(world.componentCount<Position>() == 2000u);

    // 全部销毁后归零
    for (EntityId e : ids)
    {
        world.destroyEntity(e);
    }
    // ids 里包含 4 的倍数的已销毁句柄，重复销毁无副作用
    MYE_EXPECT(world.entityCount() == 500u); // 新建的 500 个还活着
}

int main()
{
    return mye_test::runAll();
}
