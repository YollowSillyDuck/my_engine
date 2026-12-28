#include "engine/engine.h"

#include <chrono>

namespace mye
{
    void Engine::runRealtime(float durationSeconds)
    {
        assert(m_initialized && "Engine::runRealtime: call initialize() before runRealtime()");
        if (!m_initialized)
        {
            return;
        }

        using Clock = std::chrono::steady_clock;
        const Clock::time_point start = Clock::now();
        Clock::time_point       previous = start;

        m_running = true;
        while (m_running)
        {
            const Clock::time_point now = Clock::now();
            const float frameDelta = std::chrono::duration<float>(now - previous).count();
            previous = now;

            advanceFrame(frameDelta);

            const float elapsedReal = std::chrono::duration<float>(now - start).count();
            if (elapsedReal >= durationSeconds)
            {
                break;
            }
        }
        m_running = false;
    }
} // namespace mye
