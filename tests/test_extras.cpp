#include "core/event_queue.h"
#include "scene/hierarchy.h"

#include "test_framework.h"

#include <string>
#include <vector>

using namespace mye;

// ---------------- M7：事件队列 ----------------
namespace
{
    struct DamageEvent
    {
        int         amount = 0;
        std::string target;
    };

    struct HealEvent
    {
        int amount = 0;
    };
} // namespace

MYE_TEST(test_event_queue_publish_consume)
{
    EventQueue queue;
    MYE_EXPECT(queue.empty());
    MYE_EXPECT(queue.size() == 0);

    queue.publish(DamageEvent{ 10, "player" });
    queue.publish(HealEvent{ 5 });
    queue.publish(DamageEvent{ 25, "boss" });

    MYE_EXPECT(queue.size() == 3);
    MYE_EXPECT(queue.count<DamageEvent>() == 2);
    MYE_EXPECT(queue.count<HealEvent>() == 1);
    MYE_EXPECT(queue.count<HealEvent>() == 1);

    int                      totalDamage = 0;
    std::vector<std::string> targets;
    const std::size_t        consumed = queue.consume<DamageEvent>([&](DamageEvent& e) {
        totalDamage += e.amount;
        targets.push_back(e.target);
    });

    MYE_EXPECT(consumed == 2);
    MYE_EXPECT(totalDamage == 35);
    MYE_EXPECT(targets.size() == 2 && targets[0] == "player" && targets[1] == "boss"); // 保持发布顺序
    MYE_EXPECT(queue.size() == 1);                                                    // HealEvent 保留
    MYE_EXPECT(queue.count<DamageEvent>() == 0);
    MYE_EXPECT(queue.count<HealEvent>() == 1);

    int totalHeal = 0;
    MYE_EXPECT(queue.consume<HealEvent>([&](HealEvent& e) { totalHeal += e.amount; }) == 1);
    MYE_EXPECT(totalHeal == 5);
    MYE_EXPECT(queue.empty());

    // 队列为空时消费返回 0，不调用回调
    int called = 0;
    MYE_EXPECT(queue.consume<DamageEvent>([&](DamageEvent&) { ++called; }) == 0);
    MYE_EXPECT(called == 0);

    // 回调里继续 publish 同类型事件：不会在本轮被消费，留到下一次
    queue.publish(HealEvent{ 1 });
    int outer = 0;
    queue.consume<HealEvent>([&](HealEvent& e) {
        outer += e.amount;
        queue.publish(HealEvent{ 100 });
    });
    MYE_EXPECT(outer == 1);
    MYE_EXPECT(queue.size() == 1);
    MYE_EXPECT(queue.count<HealEvent>() == 1);

    int inner = 0;
    queue.consume<HealEvent>([&](HealEvent& e) { inner += e.amount; });
    MYE_EXPECT(inner == 100);
    MYE_EXPECT(queue.empty());

    // clear 丢弃所有未消费事件
    queue.publish(DamageEvent{ 1, "a" });
    queue.publish(HealEvent{ 2 });
    MYE_EXPECT(queue.size() == 2);
    queue.clear();
    MYE_EXPECT(queue.empty());
}

// ---------------- M7：层级父子关系 ----------------
MYE_TEST(test_hierarchy_parent_child)
{
    World    world;
    EntityId root      = world.createEntity();
    EntityId childA    = world.createEntity();
    EntityId childB    = world.createEntity();
    EntityId grandChild = world.createEntity();

    MYE_EXPECT(hierarchy::parentOf(world, root) == kInvalidEntity);
    MYE_EXPECT(hierarchy::parentOf(world, childA) == kInvalidEntity);

    MYE_EXPECT(hierarchy::setParent(world, childA, root));
    MYE_EXPECT(hierarchy::setParent(world, childB, root));
    MYE_EXPECT(hierarchy::setParent(world, grandChild, childA));

    MYE_EXPECT(hierarchy::parentOf(world, childA) == root);
    MYE_EXPECT(hierarchy::parentOf(world, childB) == root);
    MYE_EXPECT(hierarchy::parentOf(world, grandChild) == childA);
    MYE_EXPECT(hierarchy::parentOf(world, root) == kInvalidEntity);

    const Children* rootChildren = world.tryGet<Children>(root);
    MYE_EXPECT(rootChildren != nullptr);
    MYE_EXPECT(rootChildren != nullptr && rootChildren->value.size() == 2);
    MYE_EXPECT(rootChildren != nullptr && rootChildren->value[0] == childA && rootChildren->value[1] == childB);
    MYE_EXPECT(world.has<Children>(childA));
    MYE_EXPECT(!world.has<Children>(childB)); // 没有子节点的实体不挂 Children 组件

    MYE_EXPECT(hierarchy::isAncestor(world, root, grandChild));
    MYE_EXPECT(hierarchy::isAncestor(world, childA, grandChild));
    MYE_EXPECT(!hierarchy::isAncestor(world, grandChild, root));
    MYE_EXPECT(!hierarchy::isAncestor(world, root, root)); // 不含自身
    MYE_EXPECT(!hierarchy::isAncestor(world, childB, grandChild));

    // 重复挂到同一个父节点：幂等，不重复写入 Children
    MYE_EXPECT(hierarchy::setParent(world, childA, root));
    MYE_EXPECT(world.get<Children>(root).value.size() == 2);

    // 会形成环的挂载被拒绝，状态不变
    MYE_EXPECT(!hierarchy::setParent(world, root, grandChild));
    MYE_EXPECT(!hierarchy::setParent(world, root, root));
    MYE_EXPECT(!hierarchy::setParent(world, childA, childA));
    MYE_EXPECT(hierarchy::parentOf(world, root) == kInvalidEntity);
    MYE_EXPECT(hierarchy::parentOf(world, childA) == root);
    MYE_EXPECT(hierarchy::parentOf(world, grandChild) == childA);

    // 改挂到另一个父节点：自动从旧父节点的 Children 移除
    MYE_EXPECT(hierarchy::setParent(world, grandChild, childB));
    MYE_EXPECT(hierarchy::parentOf(world, grandChild) == childB);
    MYE_EXPECT(!world.has<Children>(childA)); // childA 列表空了 → Children 组件被移除
    MYE_EXPECT(world.get<Children>(childB).value.size() == 1);
    MYE_EXPECT(world.get<Children>(childB).value[0] == grandChild);

    // 解除父子关系
    hierarchy::clearParent(world, childB);
    MYE_EXPECT(hierarchy::parentOf(world, childB) == kInvalidEntity);
    MYE_EXPECT(!world.has<Parent>(childB));
    MYE_EXPECT(world.get<Children>(root).value.size() == 1); // root 只剩 childA
    MYE_EXPECT(hierarchy::parentOf(world, grandChild) == childB);
}

MYE_TEST(test_hierarchy_invalid_operations)
{
    World    world;
    EntityId a = world.createEntity();
    EntityId b = world.createEntity();

    // parent 传 kInvalidEntity 视为解除父子关系
    MYE_EXPECT(hierarchy::setParent(world, a, b));
    MYE_EXPECT(hierarchy::setParent(world, a, kInvalidEntity));
    MYE_EXPECT(hierarchy::parentOf(world, a) == kInvalidEntity);
    MYE_EXPECT(!world.has<Children>(b));

    // 对无效 child / 已销毁实体操作
    MYE_EXPECT(!hierarchy::setParent(world, kInvalidEntity, b));
    world.destroyEntity(b);
    MYE_EXPECT(!hierarchy::setParent(world, a, b));
    MYE_EXPECT(hierarchy::parentOf(world, kInvalidEntity) == kInvalidEntity);
    hierarchy::clearParent(world, kInvalidEntity); // 安全无操作
    hierarchy::destroySubtree(world, kInvalidEntity);
    MYE_EXPECT(world.isAlive(a));
}

MYE_TEST(test_hierarchy_destroy_subtree)
{
    World    world;
    EntityId root  = world.createEntity();
    EntityId a     = world.createEntity();
    EntityId b     = world.createEntity();
    EntityId a1    = world.createEntity();
    EntityId a2    = world.createEntity();
    EntityId other = world.createEntity();

    MYE_EXPECT(hierarchy::setParent(world, a, root));
    MYE_EXPECT(hierarchy::setParent(world, b, root));
    MYE_EXPECT(hierarchy::setParent(world, a1, a));
    MYE_EXPECT(hierarchy::setParent(world, a2, a));
    MYE_EXPECT(world.entityCount() == 6);

    hierarchy::destroySubtree(world, root);

    MYE_EXPECT(!world.isAlive(root));
    MYE_EXPECT(!world.isAlive(a));
    MYE_EXPECT(!world.isAlive(b));
    MYE_EXPECT(!world.isAlive(a1));
    MYE_EXPECT(!world.isAlive(a2));
    MYE_EXPECT(world.isAlive(other));
    MYE_EXPECT(world.entityCount() == 1);
    MYE_EXPECT(world.componentCount<Parent>() == 0);
    MYE_EXPECT(world.componentCount<Children>() == 0);

    // 销毁中间节点只销毁它的子树，父节点保留且正确摘除子节点
    EntityId p  = world.createEntity();
    EntityId c  = world.createEntity();
    EntityId gc = world.createEntity();
    MYE_EXPECT(hierarchy::setParent(world, c, p));
    MYE_EXPECT(hierarchy::setParent(world, gc, c));

    hierarchy::destroySubtree(world, c);
    MYE_EXPECT(world.isAlive(p));
    MYE_EXPECT(!world.isAlive(c));
    MYE_EXPECT(!world.isAlive(gc));
    MYE_EXPECT(!world.has<Children>(p)); // p 的子节点全部移除后 Children 组件被清理
    MYE_EXPECT(world.isAlive(other));
}
