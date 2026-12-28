// mye quickstart：用组件拼装不同种类的对象，并让它们逐帧运动。
//
// 拼装组合：
//   player = Position + Velocity + Health
//   bullet = Position + Velocity
//   pickup = Position + Health
//
// 每帧 MovementSystem 只处理同时拥有 Position + Velocity 的实体，
// 没有 Velocity 的 pickup 自动被跳过 —— 这就是 ECS "按组件组合筛选" 的核心。
#include "ecs/command_buffer.h"
#include "ecs/world.h"

#include <cstdio>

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

int main()
{
    mye::World world;

    // --- 拼装三种不同的对象（目前统一用 Entity 表示，M4 之后会包一层 GameObject 句柄） ---
    mye::EntityId player = world.createEntity();
    world.add<Position>(player, Position{ 0.f, 0.f });
    world.add<Velocity>(player, Velocity{ 1.f, 0.f });
    world.add<Health>(player, Health{ 100 });

    mye::EntityId bullet = world.createEntity();
    world.add<Position>(bullet, Position{ 3.f, 0.f });
    world.add<Velocity>(bullet, Velocity{ 6.f, 0.f });

    mye::EntityId pickup = world.createEntity();
    world.add<Position>(pickup, Position{ 5.f, 3.f });
    world.add<Health>(pickup, Health{ 25 });

    std::printf("entities: %u, Position=%u Velocity=%u Health=%u\n",
                world.entityCount(),
                world.componentCount<Position>(),
                world.componentCount<Velocity>(),
                world.componentCount<Health>());

    const float dt = 0.5f;
    for (int frame = 1; frame <= 3; ++frame)
    {
        // MovementSystem：只影响同时拥有 Position + Velocity 的实体（player、bullet）
        world.each<Position, Velocity>([dt](mye::EntityId, Position& p, Velocity& v) {
            p.x += v.vx * dt;
            p.y += v.vy * dt;
        });

        const Position& pp = world.get<Position>(player);
        const Position& bp = world.get<Position>(bullet);
        const Position& kp = world.get<Position>(pickup);
        std::printf("frame %d: player=(%.1f, %.1f) bullet=(%.1f, %.1f) pickup=(%.1f, %.1f)\n",
                    frame, pp.x, pp.y, bp.x, bp.y, kp.x, kp.y);
    }

    // --- 遍历中安全地销毁实体：交给 CommandBuffer 延迟提交 ---
    mye::CommandBuffer cmd;
    world.each<Position>([&](mye::EntityId e, Position& p) {
        if (p.x > 10.f)
        {
            cmd.destroy(e); // 子弹飞出边界 → 只记录命令，绝不在遍历中直接 destroy
        }
    });
    cmd.flush(world);

    std::printf("after flush: entities=%u (bullet alive=%s)\n",
                world.entityCount(),
                world.isAlive(bullet) ? "yes" : "no");
    return 0;
}
