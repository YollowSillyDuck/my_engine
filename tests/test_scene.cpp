#include "ecs/command_buffer.h"
#include "scene/game_object.h"
#include "scene/prefab.h"
#include "scene/scene.h"

#include "test_framework.h"

#include <string>
#include <vector>

using namespace mye;

// ---------------- M4 测试用组件 ----------------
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

    struct Tag
    {
        std::string value;
    };
} // namespace

// ---------------- GameObject：句柄 + 链式拼装 ----------------
MYE_TEST(test_game_object_basic)
{
    Scene scene;
    MYE_EXPECT(scene.gameObjectCount() == 0);

    GameObject go = scene.createGameObject();
    MYE_EXPECT(go.isValid());
    MYE_EXPECT(go.id().isValid());
    MYE_EXPECT(go.world() == &scene.world());
    MYE_EXPECT(scene.gameObjectCount() == 1);
    MYE_EXPECT(!go.has<Position>());
    MYE_EXPECT(go.tryGet<Position>() == nullptr);

    // 链式拼装：add 返回 *this
    go.add(Position{ 1.f, 2.f }).add(Velocity{ 3.f, 4.f });
    MYE_EXPECT(go.has<Position>());
    MYE_EXPECT(go.has<Velocity>());
    MYE_EXPECT(go.get<Position>().x == 1.f);
    MYE_EXPECT(go.get<Position>().y == 2.f);
    MYE_EXPECT(go.get<Velocity>().vx == 3.f);

    // 通过引用修改写回池中
    go.get<Velocity>().vx = 30.f;
    MYE_EXPECT(go.get<Velocity>().vx == 30.f);

    // emplace 默认构造
    go.emplace<Health>();
    MYE_EXPECT(go.get<Health>().hp == 100);

    // add 同类型 = 覆盖
    go.add(Health{ 55 });
    MYE_EXPECT(go.get<Health>().hp == 55);

    // remove 链式
    go.remove<Velocity>().remove<Health>();
    MYE_EXPECT(!go.has<Velocity>());
    MYE_EXPECT(!go.has<Health>());
    MYE_EXPECT(go.has<Position>());
    MYE_EXPECT(scene.world().componentCount<Velocity>() == 0);

    // 非平凡类型（含 std::string）
    go.add(Tag{ "player" });
    MYE_EXPECT(go.get<Tag>().value == "player");
    go.add(Tag{ "hero" });
    MYE_EXPECT(go.get<Tag>().value == "hero");

    // 销毁：句柄与其副本全部失效
    EntityId   rawId = go.id();
    GameObject copy  = go;
    MYE_EXPECT(copy == go);
    go.destroy();
    MYE_EXPECT(!go.isValid());
    MYE_EXPECT(!copy.isValid());
    MYE_EXPECT(go == copy); // 句柄标识不变：仍是同一个实体的句柄，只是都失效了
    MYE_EXPECT(scene.gameObjectCount() == 0);
    MYE_EXPECT(!scene.world().isAlive(rawId));
    MYE_EXPECT(go.tryGet<Position>() == nullptr);
    MYE_EXPECT(copy.tryGet<Position>() == nullptr);

    // 重复 destroying 无副作用
    go.destroy();
    MYE_EXPECT(scene.gameObjectCount() == 0);
}

MYE_TEST(test_game_object_invalid)
{
    GameObject empty;
    MYE_EXPECT(!empty.isValid());
    MYE_EXPECT(empty.world() == nullptr);
    MYE_EXPECT(!empty.id().isValid());
    MYE_EXPECT(!empty.has<Position>());
    MYE_EXPECT(empty.tryGet<Position>() == nullptr);

    // 两个默认构造的无效句柄相等
    GameObject otherEmpty;
    MYE_EXPECT(empty == otherEmpty);
}

// ---------------- Scene：工厂 + GameObject 查询 ----------------
MYE_TEST(test_scene_each)
{
    Scene scene;

    GameObject a = scene.createGameObject();
    a.add(Position{ 1.f, 0.f }).add(Velocity{ 0.5f, 0.f });

    GameObject b = scene.createGameObject();
    b.add(Position{ 2.f, 0.f }).add(Velocity{ 1.f, 0.f });

    GameObject c = scene.createGameObject();
    c.add(Position{ 3.f, 0.f }); // 没有 Velocity

    MYE_EXPECT(scene.gameObjectCount() == 3);

    int                     visited = 0;
    std::vector<GameObject> seen;
    scene.each<Position, Velocity>([&](GameObject go, Position& p, Velocity& v) {
        ++visited;
        seen.push_back(go);
        p.x += v.vx;
    });

    MYE_EXPECT(visited == 2);
    MYE_EXPECT(a.get<Position>().x == 1.5f);
    MYE_EXPECT(b.get<Position>().x == 3.f);
    MYE_EXPECT(c.get<Position>().x == 3.f); // 没被命中，保持原值

    MYE_EXPECT(seen.size() == 2);
    bool sawA = false;
    bool sawB = false;
    for (const GameObject& go : seen)
    {
        MYE_EXPECT(go.isValid());
        sawA = sawA || (go == a);
        sawB = sawB || (go == b);
    }
    MYE_EXPECT(sawA && sawB);

    // 迭代锁在 Scene 层同样生效
    bool locked = false;
    scene.each<Position>([&](GameObject, Position&) { locked = scene.world().isIterating(); });
    MYE_EXPECT(locked);
    MYE_EXPECT(!scene.world().isIterating());
}

// ---------------- Prefab：模板化拼装 + 独立实例 ----------------
MYE_TEST(test_prefab_instantiate)
{
    Scene scene;

    Prefab bullet;
    bullet.add(Position{ 3.f, 0.f }).add(Velocity{ 6.f, 0.f });
    MYE_EXPECT(!bullet.empty());
    MYE_EXPECT(bullet.size() == 2);

    // 同一模板实例化两次：两个不同实体，组件互相独立
    GameObject b1 = bullet.instantiate(scene);
    GameObject b2 = bullet.instantiate(scene);
    MYE_EXPECT(scene.gameObjectCount() == 2);
    MYE_EXPECT(b1.isValid() && b2.isValid());
    MYE_EXPECT(b1.id() != b2.id());
    MYE_EXPECT(b1.get<Position>().x == 3.f);
    MYE_EXPECT(b2.get<Position>().x == 3.f);
    MYE_EXPECT(b1.get<Velocity>().vx == 6.f);
    MYE_EXPECT(b2.get<Velocity>().vx == 6.f);

    // 修改一个实例不影响另一个，也不污染模板
    b1.get<Position>().x = 99.f;
    MYE_EXPECT(b2.get<Position>().x == 3.f);
    GameObject b3 = bullet.instantiate(scene);
    MYE_EXPECT(b3.get<Position>().x == 3.f);

    // 同类型多次 add：后者覆盖前者
    Prefab overridden;
    overridden.add(Position{ 1.f, 1.f }).add(Position{ 9.f, 9.f });
    GameObject o = overridden.instantiate(scene);
    MYE_EXPECT(o.get<Position>().x == 9.f);
    MYE_EXPECT(o.get<Position>().y == 9.f);

    // emplace<T>()：默认构造组件
    Prefab defaults;
    defaults.emplace<Health>();
    GameObject d = defaults.instantiate(scene);
    MYE_EXPECT(d.has<Health>());
    MYE_EXPECT(d.get<Health>().hp == 100);

    // 空模板：只创建空 GameObject
    Prefab      blank;
    GameObject e = blank.instantiate(scene);
    MYE_EXPECT(e.isValid());
    MYE_EXPECT(!e.has<Position>());

    // Prefab 可拷贝，拷贝后照样能实例化
    Prefab     copy = bullet;
    GameObject c    = copy.instantiate(scene);
    MYE_EXPECT(c.isValid());
    MYE_EXPECT(c.get<Position>().x == 3.f);
    MYE_EXPECT(c.get<Velocity>().vx == 6.f);

    // 含 std::string 的组件也能进 Prefab（依赖拷贝而非移动）
    Prefab tagged;
    tagged.add(Tag{ "enemy" });
    GameObject t1 = tagged.instantiate(scene);
    MYE_EXPECT(t1.get<Tag>().value == "enemy");
    t1.get<Tag>().value = "boss";
    GameObject t2 = tagged.instantiate(scene);
    MYE_EXPECT(t2.get<Tag>().value == "enemy");
}

// ---------------- Scene + Prefab + CommandBuffer 联动 ----------------
MYE_TEST(test_scene_with_command_buffer)
{
    Scene scene;

    Prefab enemy;
    enemy.add(Position{ 0.f, 0.f }).add(Velocity{ 1.f, 0.f }).add(Health{ 50 });
    for (int i = 0; i < 5; ++i)
    {
        enemy.instantiate(scene);
    }
    MYE_EXPECT(scene.gameObjectCount() == 5);

    // 遍历期间只记录销毁命令，flush 统一提交
    CommandBuffer cmd;
    scene.each<Position, Velocity>([&](GameObject go, Position& p, Velocity& v) {
        p.x += v.vx;
        if (p.x > 0.5f)
        {
            cmd.destroy(go.id());
        }
    });

    MYE_EXPECT(scene.gameObjectCount() == 5); // flush 之前结构不变
    MYE_EXPECT(cmd.size() == 5);

    cmd.flush(scene.world());
    MYE_EXPECT(cmd.empty());
    MYE_EXPECT(scene.gameObjectCount() == 0);
    MYE_EXPECT(scene.world().componentCount<Position>() == 0);

    // 全部销毁后从同一 Scene 继续创建：复用槽位、旧句柄彻底失效
    GameObject fresh = scene.createGameObject();
    MYE_EXPECT(fresh.isValid());
    MYE_EXPECT(!fresh.has<Position>());
    MYE_EXPECT(scene.gameObjectCount() == 1);
}
