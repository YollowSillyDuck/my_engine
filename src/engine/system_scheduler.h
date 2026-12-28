#pragma once

#include "core/type_id.h"
#include "ecs/world.h"
#include "engine/system.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace mye
{
    /// SystemScheduler：注册 System，按优先级从低到高执行，并统一管理生命周期。
    ///
    ///   - priority 越小越先执行；priority 相同的按注册先后稳定排序；
    ///   - start(world)   按执行顺序调用各 System 的 onStart；
    ///   - update(world)  跳过被禁用的 System，按执行顺序调用 onUpdate；
    ///   - shutdown(world) 按执行顺序的逆序调用 onDestroy。
    class SystemScheduler
    {
    public:
        SystemScheduler() = default;
        SystemScheduler(const SystemScheduler&)            = delete;
        SystemScheduler& operator=(const SystemScheduler&) = delete;

        /// 注册 System（默认优先级 0），返回引用便于调用方继续配置
        template <typename T, typename... Args>
        T& addSystem(Args&&... args)
        {
            return addSystemWithPriority<T>(0, std::forward<Args>(args)...);
        }

        /// 以指定优先级注册 System；priority 越小越先执行
        template <typename T, typename... Args>
        T& addSystemWithPriority(int priority, Args&&... args)
        {
            static_assert(std::is_base_of<System, T>::value, "T must derive from mye::System");
            static_assert(!std::is_abstract<T>::value, "T must implement onUpdate()");

            auto system = std::make_unique<T>(std::forward<Args>(args)...);
            T*   raw    = system.get();

            Entry entry;
            entry.system   = std::move(system);
            entry.priority = priority;
            entry.order    = m_nextOrder++;
            entry.type     = typeId<T>();
            m_entries.push_back(std::move(entry));

            // 按 priority 稳定排序：相同 priority 保持注册顺序
            std::stable_sort(m_entries.begin(), m_entries.end(),
                             [](const Entry& a, const Entry& b) { return a.priority < b.priority; });

            // 如果调度器已在运行，新 System 立即补一次 onStart
            if (m_started && m_world != nullptr)
            {
                raw->onStart(*m_world);
            }
            return *raw;
        }

        /// 按类型查找已注册的 System（可能是用户通过 addSystem 得到的对象）；不存在返回 nullptr
        template <typename T>
        T* findSystem()
        {
            const TypeId id = typeId<T>();
            for (auto& entry : m_entries)
            {
                if (entry.type == id)
                {
                    return static_cast<T*>(entry.system.get());
                }
            }
            return nullptr;
        }

        template <typename T>
        const T* findSystem() const
        {
            const TypeId id = typeId<T>();
            for (const auto& entry : m_entries)
            {
                if (entry.type == id)
                {
                    return static_cast<const T*>(entry.system.get());
                }
            }
            return nullptr;
        }

        /// 启动：按执行顺序调用每个 System 的 onStart
        void start(World& world)
        {
            assert(!m_started && "SystemScheduler::start: already started");
            if (m_started)
            {
                return;
            }
            m_world   = &world;
            m_started = true;
            for (auto& entry : m_entries)
            {
                entry.system->onStart(world);
            }
        }

        /// 每步调用：按执行顺序调用所有已启用 System 的 onUpdate
        void update(World& world, float deltaTime)
        {
            assert(m_started && "SystemScheduler::update: call start() before update()");
            if (!m_started)
            {
                return;
            }
            for (auto& entry : m_entries)
            {
                if (entry.system->isEnabled())
                {
                    entry.system->onUpdate(world, deltaTime);
                }
            }
        }

        /// 关闭：按执行顺序的逆序调用 onDestroy
        void shutdown(World& world)
        {
            if (!m_started)
            {
                return;
            }
            for (auto it = m_entries.rbegin(); it != m_entries.rend(); ++it)
            {
                it->system->onDestroy(world);
            }
            m_started = false;
            m_world   = nullptr;
        }

        bool   isStarted() const noexcept { return m_started; }
        size_t size() const noexcept { return m_entries.size(); }

    private:
        struct Entry
        {
            std::unique_ptr<System> system;
            int                     priority = 0;
            size_t                  order    = 0;
            TypeId                  type     = 0;
        };

        std::vector<Entry> m_entries;
        size_t             m_nextOrder = 0;
        bool               m_started   = false;
        World*             m_world     = nullptr;
    };
} // namespace mye
