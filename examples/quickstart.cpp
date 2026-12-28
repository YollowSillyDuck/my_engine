// mye quickstart：用 GameObject + Prefab 拼装不同种类的对象，并让它们逐帧运动。
//
// 拼装组合：
//   player = Position + Velocity + Health
//   bullet = Position + Velocity           （由 Prefab 批量实例化）
//   pickup = Position + Health
//
// 每帧 MovementSystem 只处理同时拥有 Position + Velocity 的 GameObject，
// 没有 Velocity 的 pickup 自动被跳过 —— 这就是 ECS "按组件组合筛选" 的核心。
#include "ecs/command_buffer.h"
#include "scene/prefab.h"
#include "scene/scene.h"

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
    mye::Scene scene;

    // --- 链式拼装：player ---
    mye::GameObject player = scene.createGameObject();
    player.add(Position{ 0.f, 0.f }).add(Velocity{ 1.f, 0.f }).add(Health{ 100 });

    // --- 模板化拼装：用 Prefab 批量生成子弹，每个实例拥有独立的组件副本 ---
    mye::Prefab bulletPrefab;
    bulletPrefab.add(Position{ 3.f, 0.f }).add(Velocity{ 6.f, 0.f });

    mye::GameObject bullet  = bulletPrefab.instantiate(scene);
    mye::GameObject bullet2 = bulletPrefab.instantiate(scene);

    // --- 链式拼装：pickup（没有 Velocity，不会被运动系统命中） ---
    mye::GameObject pickup = scene.createGameObject();
    pickup.add(Position{ 5.f, 3.f }).add(Health{ 25 });

    std::printf("game objects: %u, Position=%u Velocity=%u Health=%u\n",
                static_cast<unsigned>(scene.gameObjectCount()),
                scene.world().componentCount<Position>(),
                scene.world().componentCount<Velocity>(),
                scene.world().componentCount<Health>());

    const float dt = 0.5f;
    for (int frame = 1; frame <= 3; ++frame)
    {
        // MovementSystem：只影响同时拥有 Position + Velocity 的 GameObject（player、bullet）
        scene.each<Position, Velocity>([dt](mye::GameObject, Position& p, Velocity& v) {
            p.x += v.vx * dt;
            p.y += v.vy * dt;
        });

        const Position& pp = player.get<Position>();
        const Position& bp = bullet.get<Position>();
        const Position& b2 = bullet2.get<Position>();
        const Position& kp = pickup.get<Position>();
        std::printf("frame %d: player=(%.1f, %.1f) bullet=(%.1f, %.1f) bullet2=(%.1f, %.1f) pickup=(%.1f, %.1f)\n",
                    frame, pp.x, pp.y, bp.x, bp.y, b2.x, b2.y, kp.x, kp.y);
    }

    // --- 遍历中安全销毁：飞出边界的子弹交给 CommandBuffer 延迟提交 ---
    mye::CommandBuffer cmd;
    scene.each<Position>([&](mye::GameObject go, Position& p) {
        if (p.x > 10.f)
        {
            cmd.destroy(go.id());
        }
    });
    cmd.flush(scene.world());

    std::printf("after flush: game objects=%u (bullet alive=%s, bullet2 alive=%s)\n",
                static_cast<unsigned>(scene.gameObjectCount()),
                bullet.isValid() ? "yes" : "no",
                bullet2.isValid() ? "yes" : "no");
    return 0;
}
