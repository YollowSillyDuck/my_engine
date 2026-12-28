// mye demo：固定时间步主循环 + System 调度（M5 / M6）。
//
// 演示三件事：
//   1. System 通过 world.each<Ts...> 按组件组合筛选实体，每条 System 只做一件事；
//   2. SystemScheduler 按 priority 从小到大执行：Gravity(-10) → Movement(0) → Lifetime(10)；
//   3. Engine 以固定时间步驱动：runFixed(1) 永远用同一个 dt 推进一帧。
#include "ecs/command_buffer.h"
#include "engine/engine.h"
#include "scene/prefab.h"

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

struct Gravity
{
    float ay = 0.f;
};

struct Health
{
    int hp = 100;
};

struct Lifetime
{
    float remaining = 0.f;
};

/// 优先级 -10：给同时拥有 Velocity + Gravity 的实体施加竖直加速度
class GravitySystem : public mye::System
{
public:
    const char* name() const noexcept override { return "GravitySystem"; }

    void onUpdate(mye::World& world, float deltaTime) override
    {
        world.each<Velocity, Gravity>([deltaTime](mye::EntityId, Velocity& velocity, Gravity& gravity) {
            velocity.vy += gravity.ay * deltaTime;
        });
    }
};

/// 优先级 0：把速度积分到位置上（只处理同时拥有 Position + Velocity 的实体）
class MovementSystem : public mye::System
{
public:
    const char* name() const noexcept override { return "MovementSystem"; }

    void onUpdate(mye::World& world, float deltaTime) override
    {
        world.each<Position, Velocity>([deltaTime](mye::EntityId, Position& position, Velocity& velocity) {
            position.x += velocity.vx * deltaTime;
            position.y += velocity.vy * deltaTime;
        });
    }
};

/// 优先级 10：倒计时，归零的实体通过 CommandBuffer 延迟销毁
class LifetimeSystem : public mye::System
{
public:
    const char* name() const noexcept override { return "LifetimeSystem"; }

    void onUpdate(mye::World& world, float deltaTime) override
    {
        world.each<Lifetime>([this, deltaTime](mye::EntityId e, Lifetime& lifetime) {
            lifetime.remaining -= deltaTime;
            if (lifetime.remaining <= 0.f)
            {
                m_commands.destroy(e); // 遍历中只记命令，不直接改结构
            }
        });
        m_commands.flush(world); // 遍历结束后统一提交
    }

private:
    mye::CommandBuffer m_commands;
};

int main()
{
    mye::Engine engine(0.25f); // 固定步长 0.25 秒，方便打印数值
    mye::Scene& scene = engine.scene();

    // player：有重力（每步向下加速）、有速度、没有寿命
    mye::GameObject player = scene.createGameObject();
    player.add(Position{ 0.f, 0.f }).add(Velocity{ 10.f, 0.f }).add(Gravity{ -10.f }).add(Health{ 100 });

    // bullet：用 Prefab 批量实例化，有速度 + 寿命（0.75 秒后消失）
    mye::Prefab bulletPrefab;
    bulletPrefab.add(Position{ 2.f, 0.f }).add(Velocity{ 8.f, 0.f }).add(Lifetime{ 0.75f });
    mye::GameObject bulletA = bulletPrefab.instantiate(scene);
    mye::GameObject bulletB = bulletPrefab.instantiate(scene);

    // pickup：没有 Velocity，不会被 GravitySystem / MovementSystem 处理
    mye::GameObject pickup = scene.createGameObject();
    pickup.add(Position{ 5.f, 3.f }).add(Health{ 25 });

    // 注册 System；priority 越小越先执行
    engine.scheduler().addSystemWithPriority<GravitySystem>(-10);
    engine.scheduler().addSystem<MovementSystem>(); // 默认优先级 0
    engine.scheduler().addSystemWithPriority<LifetimeSystem>(10);

    engine.initialize();

    std::printf("demo: fixed dt=%.2f s, objects=%u, systems: Gravity(-10) -> Movement(0) -> Lifetime(10)\n",
                engine.fixedDeltaTime(),
                static_cast<unsigned>(scene.gameObjectCount()));

    for (int frame = 1; frame <= 4; ++frame)
    {
        engine.runFixed(1); // 固定步：每一帧都用 dt = 0.25

        const Position& pp = player.get<Position>();
        const Position* bp = bulletA.tryGet<Position>();
        const Position& kp = pickup.get<Position>();
        std::printf("frame %d (t=%.2f): player=(%.2f, %.2f) pickup=(%.1f, %.1f) bulletA=%s objects=%u\n",
                    frame,
                    engine.elapsedTime(),
                    pp.x,
                    pp.y,
                    kp.x,
                    kp.y,
                    bp != nullptr ? "alive" : "destroyed",
                    static_cast<unsigned>(scene.gameObjectCount()));
        if (bp != nullptr)
        {
            const Position& b2 = bulletB.get<Position>();
            std::printf("             bulletA=(%.2f, %.2f) bulletB=(%.2f, %.2f)\n", bp->x, bp->y, b2.x, b2.y);
        }
    }

    engine.shutdown();
    std::printf("engine stopped: frames=%u simulated time=%.2f s\n",
                static_cast<unsigned>(engine.frameCount()),
                engine.elapsedTime());
    return 0;
}
