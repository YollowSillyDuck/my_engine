#pragma once

#include "ecs/world.h"

#include <cstddef>
#include <functional>
#include <utility>
#include <vector>

namespace mye
{
    /// 延迟命令缓冲：把“增/删组件、销毁实体”这些结构变更先记下来，等 each() 遍历结束后统一 flush。
    ///
    /// 为什么需要它：each() 遍历期间如果直接增删组件，dense 数组会被打乱 → 迭代失效甚至越界。
    /// 用法：
    ///     CommandBuffer cmd;
    ///     world.each<Health>([&](EntityId e, Health& h) {
    ///         if (h.hp <= 0) cmd.destroy(e);
    ///     });
    ///     cmd.flush(world);   // 统一生效
    ///
    /// 每条命令执行时都会重新检查实体是否存活，因此“先 destroy 再 add”的 add 会被安全跳过。
    class CommandBuffer
    {
    public:
        /// 延迟添加/覆盖组件（立即按值捕获，适合遍历中产生的数据）
        template <typename T>
        void add(EntityId e, T value)
        {
            m_ops.emplace_back([e, value = std::move(value)](World& world) mutable {
                if (world.isAlive(e))
                {
                    world.emplace<T>(e, std::move(value));
                }
            });
        }

        /// 延迟添加默认构造的组件
        template <typename T>
        void emplace(EntityId e)
        {
            m_ops.emplace_back([e](World& world) {
                if (world.isAlive(e))
                {
                    world.emplace<T>(e);
                }
            });
        }

        /// 延迟移除组件
        template <typename T>
        void remove(EntityId e)
        {
            m_ops.emplace_back([e](World& world) {
                if (world.isAlive(e))
                {
                    world.remove<T>(e);
                }
            });
        }

        /// 延迟销毁实体
        void destroy(EntityId e)
        {
            m_ops.emplace_back([e](World& world) {
                if (world.isAlive(e))
                {
                    world.destroyEntity(e);
                }
            });
        }

        /// 按入队顺序提交全部命令
        void flush(World& world)
        {
            // 先整体取出，避免提交过程中（理论上）再次入队造成迭代器失效
            auto ops = std::move(m_ops);
            m_ops.clear();
            for (auto& op : ops)
            {
                op(world);
            }
        }

        bool empty() const noexcept { return m_ops.empty(); }
        size_t size() const noexcept { return m_ops.size(); }
        void clear() noexcept { m_ops.clear(); }

    private:
        std::vector<std::function<void(World&)>> m_ops;
    };
} // namespace mye
