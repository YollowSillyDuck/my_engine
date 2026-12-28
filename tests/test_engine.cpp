#include "engine/engine.h"
#include "engine/system.h"
#include "engine/system_scheduler.h"

#include "test_framework.h"

#include <string>
#include <vector>

using namespace mye;

// ---------------- M5 / M6 测试用组件与 System ----------------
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
    };

    struct Trace
    {
        std::vector<std::string> events;
    };

    class TraceSystem : public System
    {
    public:
        TraceSystem(const char* name, Trace& trace) : m_name(name), m_trace(trace) {}

        const char* name() const noexcept override { return m_name; }

        void onStart(World&) override { m_trace.events.push_back(std::string(m_name) + ".start"); }

        void onUpdate(World&, float deltaTime) override
        {
            m_trace.events.push_back(std::string(m_name) + ".update");
            lastDelta = deltaTime;
            ++updateCount;
        }

        void onDestroy(World&) override { m_trace.events.push_back(std::string(m_name) + ".destroy"); }

        int   updateCount = 0;
        float lastDelta   = 0.f;

    private:
        const char* m_name;
        Trace&      m_trace;
    };

    class MoveSystem : public System
    {
    public:
        const char* name() const noexcept override { return "MoveSystem"; }

        void onUpdate(World& world, float deltaTime) override
        {
            world.each<Position, Velocity>([deltaTime](EntityId, Position& p, Velocity& v) {
                p.x += v.vx * deltaTime;
            });
        }
    };

    class OtherSystem : public System
    {
    public:
        void onUpdate(World&, float) override {}
    };

    std::string joinEvents(const std::vector<std::string>& events)
    {
        std::string joined;
        for (const std::string& event : events)
        {
            joined += event;
            joined += ',';
        }
        return joined;
    }
} // namespace

// ---------------- M5：SystemScheduler ----------------
MYE_TEST(test_scheduler_priority_and_lifecycle)
{
    World           world;
    SystemScheduler scheduler;
    Trace           trace;

    TraceSystem& a = scheduler.addSystemWithPriority<TraceSystem>(5, "A", trace);
    TraceSystem& b = scheduler.addSystemWithPriority<TraceSystem>(-1, "B", trace);
    TraceSystem& c = scheduler.addSystemWithPriority<TraceSystem>(0, "C", trace);
    TraceSystem& d = scheduler.addSystemWithPriority<TraceSystem>(0, "D", trace);
    (void)a;
    (void)b;
    (void)d;

    MYE_EXPECT(scheduler.size() == 4);
    MYE_EXPECT(!scheduler.isStarted());
    MYE_EXPECT(trace.events.empty());

    // 启动顺序：priority 升序，相同 priority 保持注册顺序；onStart 不触发 update
    scheduler.start(world);
    MYE_EXPECT(scheduler.isStarted());
    MYE_EXPECT(joinEvents(trace.events) == "B.start,C.start,D.start,A.start,");
    MYE_EXPECT(a.updateCount == 0 && b.updateCount == 0 && c.updateCount == 0 && d.updateCount == 0);
    trace.events.clear();

    // 更新顺序相同，且每个 System 都拿到同一个 dt
    scheduler.update(world, 0.5f);
    MYE_EXPECT(joinEvents(trace.events) == "B.update,C.update,D.update,A.update,");
    MYE_EXPECT(a.lastDelta == 0.5f && b.lastDelta == 0.5f && c.lastDelta == 0.5f && d.lastDelta == 0.5f);
    MYE_EXPECT(a.updateCount == 1 && b.updateCount == 1 && c.updateCount == 1 && d.updateCount == 1);
    trace.events.clear();

    // 禁用 C：update 跳过它，但 onStart / onDestroy 生命周期照常
    c.setEnabled(false);
    MYE_EXPECT(!c.isEnabled());
    scheduler.update(world, 0.25f);
    MYE_EXPECT(joinEvents(trace.events) == "B.update,D.update,A.update,");
    MYE_EXPECT(c.updateCount == 1);
    MYE_EXPECT(a.lastDelta == 0.25f && b.lastDelta == 0.25f && d.lastDelta == 0.25f);
    trace.events.clear();

    // 重新启用后恢复
    c.setEnabled(true);
    scheduler.update(world, 0.125f);
    MYE_EXPECT(joinEvents(trace.events) == "B.update,C.update,D.update,A.update,");
    trace.events.clear();

    // 关闭：执行顺序的逆序调用 onDestroy
    scheduler.shutdown(world);
    MYE_EXPECT(!scheduler.isStarted());
    MYE_EXPECT(joinEvents(trace.events) == "A.destroy,D.destroy,C.destroy,B.destroy,");
}

MYE_TEST(test_scheduler_find_remove_and_late_add)
{
    World           world;
    SystemScheduler scheduler;
    Trace           trace;

    TraceSystem& first = scheduler.addSystem<TraceSystem>("First", trace);
    MYE_EXPECT(scheduler.findSystem<TraceSystem>() == &first);
    MYE_EXPECT(scheduler.findSystem<MoveSystem>() == nullptr);

    scheduler.start(world);
    MYE_EXPECT(joinEvents(trace.events) == "First.start,");
    trace.events.clear();

    // 启动之后再添加：立即补一次 onStart，参与后续 update
    TraceSystem& late = scheduler.addSystemWithPriority<TraceSystem>(-1, "Late", trace);
    MYE_EXPECT(joinEvents(trace.events) == "Late.start,");
    trace.events.clear();
    MYE_EXPECT(scheduler.findSystem<TraceSystem>() == &late); // 同类型返回最先注册的

    scheduler.update(world, 0.1f);
    // Late 优先级 -1 < 0，排在 First 前面
    MYE_EXPECT(joinEvents(trace.events) == "Late.update,First.update,");
    trace.events.clear();

    OtherSystem& other = scheduler.addSystem<OtherSystem>();
    MYE_EXPECT(scheduler.findSystem<OtherSystem>() == &other);
    MYE_EXPECT(scheduler.size() == 3);

    scheduler.shutdown(world);
    // 执行顺序是 Late(-1), First(0, 先注册), Other(0, 后注册)；逆序销毁即 Other, First, Late。
    // OtherSystem 未重写 onDestroy 不记日志，所以只看到 First.destroy、Late.destroy。
    MYE_EXPECT(joinEvents(trace.events) == "First.destroy,Late.destroy,");
}

MYE_TEST(test_scheduler_runs_system_logic)
{
    World           world;
    SystemScheduler scheduler;
    scheduler.addSystem<MoveSystem>();

    EntityId a = world.createEntity();
    world.add<Position>(a, Position{ 1.f, 0.f });
    world.add<Velocity>(a, Velocity{ 2.f });

    EntityId b = world.createEntity();
    world.add<Position>(b, Position{ 5.f, 0.f }); // 没有 Velocity

    scheduler.start(world);
    scheduler.update(world, 0.5f);
    scheduler.update(world, 0.5f);
    scheduler.shutdown(world);

    MYE_EXPECT(world.get<Position>(a).x == 3.f); // 1 + 2 * 0.5 * 2
    MYE_EXPECT(world.get<Position>(b).x == 5.f);
}

// ---------------- M6：Engine 固定时间步主循环 ----------------
MYE_TEST(test_engine_step_and_run_fixed)
{
    Engine engine(0.5f);
    MYE_EXPECT(engine.fixedDeltaTime() == 0.5f);
    MYE_EXPECT(engine.maxFrameDelta() == 0.25f);
    MYE_EXPECT(engine.frameCount() == 0);
    MYE_EXPECT(engine.elapsedTime() == 0.f);
    MYE_EXPECT(!engine.isInitialized());
    MYE_EXPECT(!engine.isRunning());

    Trace trace;
    TraceSystem& sys = engine.scheduler().addSystem<TraceSystem>("Sys", trace);

    engine.initialize();
    MYE_EXPECT(engine.isInitialized());
    MYE_EXPECT(engine.isRunning());
    MYE_EXPECT(joinEvents(trace.events) == "Sys.start,");
    trace.events.clear();

    engine.step();
    MYE_EXPECT(engine.frameCount() == 1);
    MYE_EXPECT(engine.elapsedTime() == 0.5f);
    MYE_EXPECT(sys.updateCount == 1);
    MYE_EXPECT(sys.lastDelta == 0.5f);

    engine.runFixed(3);
    MYE_EXPECT(engine.frameCount() == 4);
    MYE_EXPECT(engine.elapsedTime() == 2.0f);
    MYE_EXPECT(sys.updateCount == 4);
    MYE_EXPECT(joinEvents(trace.events) == "Sys.update,Sys.update,Sys.update,Sys.update,");
    trace.events.clear();

    engine.shutdown();
    MYE_EXPECT(!engine.isInitialized());
    MYE_EXPECT(!engine.isRunning());
    MYE_EXPECT(joinEvents(trace.events) == "Sys.destroy,");
}

MYE_TEST(test_engine_fixed_timestep_accumulator)
{
    // fixedDeltaTime = 1/16 秒，全部是二进制精确小数，避免浮点比较误差
    Engine engine(0.0625f);

    Trace trace;
    TraceSystem& sys = engine.scheduler().addSystem<TraceSystem>("Sys", trace);
    engine.initialize();
    trace.events.clear();

    // 0.03125 不够一个固定步：只积累，不执行
    MYE_EXPECT(engine.advanceFrame(0.03125f) == 0);
    MYE_EXPECT(engine.frameCount() == 0);
    // 再来 0.03125：累积 0.0625 → 正好 1 步
    MYE_EXPECT(engine.advanceFrame(0.03125f) == 1);
    MYE_EXPECT(engine.frameCount() == 1);
    MYE_EXPECT(sys.lastDelta == 0.0625f);
    // 0.125 = 2 个固定步
    MYE_EXPECT(engine.advanceFrame(0.125f) == 2);
    MYE_EXPECT(engine.frameCount() == 3);

    // 单帧 1 秒被 maxFrameDelta(0.25) 截断 → 4 步，余数 0（防死亡螺旋）
    MYE_EXPECT(engine.advanceFrame(1.0f) == 4);
    MYE_EXPECT(engine.frameCount() == 7);
    // 负值当作 0
    MYE_EXPECT(engine.advanceFrame(-1.0f) == 0);
    MYE_EXPECT(engine.frameCount() == 7);

    // 0.0625 正好一步
    MYE_EXPECT(engine.advanceFrame(0.0625f) == 1);
    MYE_EXPECT(engine.frameCount() == 8);
    MYE_EXPECT(engine.elapsedTime() == 8 * 0.0625f);
    MYE_EXPECT(sys.updateCount == 8);

    // 自定义 maxFrameDelta = 0.125 → 一次 5 秒的帧只补 2 步
    engine.setMaxFrameDelta(0.125f);
    MYE_EXPECT(engine.maxFrameDelta() == 0.125f);
    MYE_EXPECT(engine.advanceFrame(5.0f) == 2);
    MYE_EXPECT(engine.frameCount() == 10);
    MYE_EXPECT(sys.updateCount == 10);

    engine.shutdown();
}

MYE_TEST(test_engine_destructor_auto_shutdown)
{
    Trace trace;
    {
        Engine engine(0.25f);
        engine.scheduler().addSystem<TraceSystem>("Auto", trace);
        engine.initialize();
        engine.runFixed(2);
    }
    // 作用域结束 → ~Engine 自动 shutdown → 触发 onDestroy
    MYE_EXPECT(joinEvents(trace.events) == "Auto.start,Auto.update,Auto.update,Auto.destroy,");
}

MYE_TEST(test_engine_with_movement_system)
{
    Engine engine(0.25f);
    engine.scheduler().addSystem<MoveSystem>();

    GameObject go = engine.scene().createGameObject();
    go.add(Position{ 0.f, 0.f }).add(Velocity{ 4.f });

    GameObject pickup = engine.scene().createGameObject();
    pickup.add(Position{ 1.f, 0.f }); // 没有 Velocity，不受影响

    engine.initialize();
    engine.runFixed(3);
    engine.shutdown();

    MYE_EXPECT(go.get<Position>().x == 3.f); // 0 + 4 * 0.25 * 3
    MYE_EXPECT(pickup.get<Position>().x == 1.f);
    MYE_EXPECT(engine.frameCount() == 3);
    MYE_EXPECT(engine.elapsedTime() == 0.75f);
}
