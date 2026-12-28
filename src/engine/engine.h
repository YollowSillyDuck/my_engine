#pragma once

#include "engine/system_scheduler.h"
#include "scene/scene.h"

#include <cassert>
#include <cstdint>

namespace mye
{
    /// Engine：把 Scene 与 SystemScheduler 组合起来，驱动固定时间步主循环。
    ///
    /// 固定时间步（fixed timestep）的意义：
    ///   游戏逻辑的 dt 永远是固定的 fixedDeltaTime，而不是"这一帧实际过了多久"。
    ///   这样无论帧率是 30 还是 144，同一段逻辑在相同步数后结果完全一致（确定性），
    ///   物理/移动这类数值积分也不会因为帧率波动而表现不同。
    ///
    /// 两种推进方式：
    ///   - step() / runFixed(n)  ：直接执行 n 个固定步（确定性，适合测试/离线模拟/demo）
    ///   - advanceFrame(frameDelta) / runRealtime(seconds)：
    ///       把一帧的真实耗时累加进 accumulator，凑够一个 fixedDeltaTime 就执行一步，
    ///       余数留到下一帧（累加器模式）；单帧耗时超过 maxFrameDelta 会被截断，
    ///       防止卡顿后一次性补几百步的"死亡螺旋"。
    class Engine
    {
    public:
        /// fixedDeltaTime：每个固定步的时长（秒），必须 > 0
        explicit Engine(float fixedDeltaTime = 1.0f / 60.0f) : m_fixedDeltaTime(fixedDeltaTime)
        {
            assert(fixedDeltaTime > 0.f && "Engine: fixedDeltaTime must be > 0");
        }

        ~Engine()
        {
            if (m_initialized)
            {
                shutdown();
            }
        }

        Engine(const Engine&)            = delete;
        Engine& operator=(const Engine&) = delete;

        Scene&       scene() noexcept { return m_scene; }
        const Scene& scene() const noexcept { return m_scene; }

        SystemScheduler&       scheduler() noexcept { return m_scheduler; }
        const SystemScheduler& scheduler() const noexcept { return m_scheduler; }

        float fixedDeltaTime() const noexcept { return m_fixedDeltaTime; }
        void  setFixedDeltaTime(float deltaTime)
        {
            assert(deltaTime > 0.f && "Engine::setFixedDeltaTime: deltaTime must be > 0");
            m_fixedDeltaTime = deltaTime;
        }

        /// 单帧真实耗时超过该值时截断（默认 0.25 秒），避免补步过多
        float maxFrameDelta() const noexcept { return m_maxFrameDelta; }
        void  setMaxFrameDelta(float maxFrameDelta)
        {
            assert(maxFrameDelta > 0.f && "Engine::setMaxFrameDelta: maxFrameDelta must be > 0");
            m_maxFrameDelta = maxFrameDelta;
        }

        bool isInitialized() const noexcept { return m_initialized; }
        bool isRunning() const noexcept { return m_running; }
        void stop() noexcept { m_running = false; }

        /// 已执行的固定步数量
        uint64_t frameCount() const noexcept { return m_frameCount; }
        /// 已推进的模拟时间（= frameCount * fixedDeltaTime）
        float elapsedTime() const noexcept { return m_elapsedTime; }

        /// 启动所有 System（调用它们的 onStart）
        void initialize()
        {
            assert(!m_initialized && "Engine::initialize: already initialized");
            if (m_initialized)
            {
                return;
            }
            m_scheduler.start(m_scene.world());
            m_initialized = true;
            m_running     = true;
        }

        /// 关闭所有 System（逆序调用 onDestroy）
        void shutdown()
        {
            if (!m_initialized)
            {
                return;
            }
            m_running = false;
            m_scheduler.shutdown(m_scene.world());
            m_initialized = false;
        }

        /// 执行一个固定步：调度一次 update，步数 +1、模拟时间前进 fixedDeltaTime
        void step()
        {
            assert(m_initialized && "Engine::step: call initialize() before step()");
            if (!m_initialized)
            {
                return;
            }
            m_scheduler.update(m_scene.world(), m_fixedDeltaTime);
            ++m_frameCount;
            m_elapsedTime += m_fixedDeltaTime;
        }

        /// 连续执行 frames 个固定步（确定性推进）
        void runFixed(int frames)
        {
            for (int i = 0; i < frames; ++i)
            {
                step();
            }
        }

        /// 把一帧的真实耗时 frameDelta 累加进累加器，按 fixedDeltaTime 拆成整数个固定步执行；
        /// 返回本帧执行的固定步数量。frameDelta 超过 maxFrameDelta 会被截断。
        int advanceFrame(float frameDelta)
        {
            assert(m_initialized && "Engine::advanceFrame: call initialize() before advanceFrame()");
            if (!m_initialized)
            {
                return 0;
            }
            if (frameDelta < 0.f)
            {
                frameDelta = 0.f;
            }
            if (frameDelta > m_maxFrameDelta)
            {
                frameDelta = m_maxFrameDelta;
            }

            m_accumulator += frameDelta;

            int steps = 0;
            while (m_accumulator >= m_fixedDeltaTime)
            {
                step();
                m_accumulator -= m_fixedDeltaTime;
                ++steps;
            }
            return steps;
        }

        /// 实时主循环：用 steady_clock 测量每帧真实耗时，经累加器驱动固定步，
        /// 直到经过 durationSeconds 秒或被 stop() 停止。
        void runRealtime(float durationSeconds);

    private:
        Scene           m_scene;
        SystemScheduler m_scheduler;

        float    m_fixedDeltaTime = 1.0f / 60.0f;
        float    m_maxFrameDelta  = 0.25f;
        float    m_accumulator    = 0.f;
        float    m_elapsedTime    = 0.f;
        uint64_t m_frameCount     = 0;

        bool m_initialized = false;
        bool m_running     = false;
    };
} // namespace mye
