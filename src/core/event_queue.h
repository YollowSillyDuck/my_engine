#pragma once

#include "core/type_id.h"

#include <any>
#include <cstddef>
#include <utility>
#include <vector>

namespace mye
{
    /// EventQueue：轻量、类型安全的事件队列（按值传递，延迟消费）。
    ///
    /// 用途：让系统之间不必互相持有引用，通过"发事件 → 下一阶段有人消费"解耦。
    /// 例如 MovementSystem 发现玩家掉出世界，publish(DamageEvent{...})，
    /// HealthSystem 在之后 consume<DamageEvent>(...) 统一扣血。
    ///
    /// 语义：
    ///   - publish<T>(event) 把事件拷贝/移动进队列（T 需可拷贝或可移动）；
    ///   - consume<T>(fn) 取出队列中所有类型为 T 的事件，逐个把副本传给 fn(T&) 后从队列移除；
    ///     其他类型的事件原样保留，返回消费的数量；
    ///   - 消费顺序与 publish 顺序一致（遇到同类型事件时只处理当前一个，再继续向后）。
    class EventQueue
    {
    public:
        /// 发布一个事件
        template <typename T>
        void publish(T event)
        {
            Entry entry;
            entry.type    = typeId<T>();
            entry.payload = std::any(std::move(event));
            m_events.push_back(std::move(entry));
        }

        /// 消费所有类型为 T 的事件；回调按 publish 顺序拿到事件副本，返回消费的数量。
        /// 回调里新 publish 的事件不会在同一次 consume 中被立即消费，而是留到下一次。
        template <typename T, typename Fn>
        std::size_t consume(Fn&& fn)
        {
            const TypeId id = typeId<T>();

            // 先把所有 T 类型事件取出（并保持原顺序），再从队列移除，最后统一回调：
            // 这样回调里继续 publish 也不会影响本轮遍历，也不会造成引用失效。
            std::vector<T> taken;
            for (std::size_t i = 0; i < m_events.size();)
            {
                if (m_events[i].type != id)
                {
                    ++i;
                    continue;
                }
                taken.push_back(std::move(std::any_cast<T&>(m_events[i].payload)));
                m_events[i] = std::move(m_events.back());
                m_events.pop_back();
                // 不递增 i：原来的末尾元素被换到了 i，还要继续检查它
            }

            for (T& event : taken)
            {
                fn(event);
            }
            return taken.size();
        }

        /// 队列中尚未消费的事件总数
        std::size_t size() const noexcept { return m_events.size(); }
        bool        empty() const noexcept { return m_events.empty(); }
        void        clear() noexcept { m_events.clear(); }

        /// 队列中尚未消费的、类型为 T 的事件数量
        template <typename T>
        std::size_t count() const noexcept
        {
            const TypeId id    = typeId<T>();
            std::size_t  found = 0;
            for (const auto& entry : m_events)
            {
                if (entry.type == id)
                {
                    ++found;
                }
            }
            return found;
        }

    private:
        struct Entry
        {
            TypeId type = 0;
            std::any payload;
        };

        std::vector<Entry> m_events;
    };
} // namespace mye
