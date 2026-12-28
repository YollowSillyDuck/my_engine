#pragma once

#include "core/type_id.h"
#include "ecs/component_pool.h"
#include "ecs/entity.h"

#include <cassert>
#include <memory>
#include <utility>
#include <vector>

namespace mye
{
    /// World = 实体注册表 + 所有组件池 + 查询入口。
    /// 上层（GameObject / Scene / System）都只是对它的一层薄封装。
    class World
    {
    public:
        World() = default;
        World(const World&)            = delete;
        World& operator=(const World&) = delete;
        ~World()                       = default;

        // ---------------- 实体生命周期 ----------------
        /// 分配一个实体：优先复用空闲槽位，槽位的 generation 保持不变（销毁时已自增）
        EntityId createEntity();

        /// 销毁实体：移除它的全部组件、回收槽位、旧句柄立即失效。对已销毁句柄重复调用无副作用。
        void destroyEntity(EntityId e);

        bool isAlive(EntityId e) const noexcept;

        /// 当前存活实体数量
        uint32_t entityCount() const noexcept { return m_aliveCount; }

        /// 是否正处于 each() 遍历期间（调试/测试用）
        bool isIterating() const noexcept { return m_iterationLock > 0; }

        // ---------------- 组件操作 ----------------
        /// 添加或覆盖组件，返回组件引用。
        /// 例：world.emplace<Position>(e, Position{ 1.f, 2.f });
        template <typename T, typename... Args>
        T& emplace(EntityId e, Args&&... args)
        {
            assert(isAlive(e) && "World::emplace: entity is not alive");
            checkNotIterating("emplace");
            return ensurePool<T>().emplace(e, std::forward<Args>(args)...);
        }

        /// emplace 的便捷别名：world.add<Position>(e, Position{ 1.f, 2.f });
        template <typename T>
        T& add(EntityId e, T value)
        {
            return emplace<T>(e, std::move(value));
        }

        /// 移除组件；实体没有该组件时返回 false
        template <typename T>
        bool remove(EntityId e)
        {
            checkNotIterating("remove");
            SparseSet<T>* pool = findPool<T>();
            if (pool == nullptr || !pool->contains(e))
            {
                return false;
            }
            pool->remove(e);
            return true;
        }

        template <typename T>
        bool has(EntityId e) const
        {
            const SparseSet<T>* pool = findPool<T>();
            return pool != nullptr && pool->contains(e);
        }

        template <typename T>
        T* tryGet(EntityId e)
        {
            SparseSet<T>* pool = findPool<T>();
            return pool == nullptr ? nullptr : pool->tryGet(e);
        }

        template <typename T>
        const T* tryGet(EntityId e) const
        {
            const SparseSet<T>* pool = findPool<T>();
            return pool == nullptr ? nullptr : pool->tryGet(e);
        }

        /// 取组件引用；实体无效或没有该组件时 assert 失败（发布版行为未定义，请先用 has/tryGet 判断）
        template <typename T>
        T& get(EntityId e)
        {
            T* component = tryGet<T>(e);
            assert(component != nullptr && "World::get: component not found (entity dead or component missing)");
            return *component;
        }

        template <typename T>
        const T& get(EntityId e) const
        {
            const T* component = tryGet<T>(e);
            assert(component != nullptr && "World::get: component not found (entity dead or component missing)");
            return *component;
        }

        /// 某类组件当前的总数量
        template <typename T>
        uint32_t componentCount() const
        {
            const SparseSet<T>* pool = findPool<T>();
            return pool == nullptr ? 0u : pool->size();
        }

        // ---------------- 查询 ----------------
        /// 对“同时拥有 Ts... 全部组件”的每个实体调用 fn(EntityId, Ts&...)。
        /// 实现：在涉及的组件池里挑最小的那个作为遍历基准，再逐个校验其余组件是否存在。
        ///
        /// 注意：遍历期间禁止增删组件、创建/销毁实体（会被 assert 拦截）。
        ///       需要在遍历中改结构时，请把命令记到 CommandBuffer，遍历结束后 flush。
        template <typename... Ts, typename Fn>
        void each(Fn&& fn)
        {
            static_assert(sizeof...(Ts) > 0, "World::each requires at least one component type");

            IComponentPool* pools[] = { static_cast<IComponentPool*>(findPool<Ts>())... };

            IComponentPool* smallest = nullptr;
            for (IComponentPool* pool : pools)
            {
                if (pool == nullptr)
                {
                    return; // 某类组件从未被添加过，不可能存在同时拥有全部组件的实体
                }
                if (smallest == nullptr || pool->size() < smallest->size())
                {
                    smallest = pool;
                }
            }

            IterationGuard guard(m_iterationLock);
            for (uint32_t i = 0; i < smallest->size(); ++i)
            {
                EntityId e = smallest->entityAt(i);
                if ((has<Ts>(e) && ...))
                {
                    fn(e, get<Ts>(e)...);
                }
            }
        }

    private:
        /// RAII 迭代锁：保证遍历期间结构不被改动
        struct IterationGuard
        {
            explicit IterationGuard(uint32_t& counter) : m_counter(counter) { ++m_counter; }
            ~IterationGuard() { --m_counter; }
            IterationGuard(const IterationGuard&)            = delete;
            IterationGuard& operator=(const IterationGuard&) = delete;

            uint32_t& m_counter;
        };

        void checkNotIterating(const char* what) const;

        /// 取得（必要时创建）T 的组件池
        template <typename T>
        SparseSet<T>& ensurePool()
        {
            const TypeId id = typeId<T>();
            if (id >= m_pools.size())
            {
                m_pools.resize(static_cast<size_t>(id) + 1);
            }
            if (!m_pools[id])
            {
                m_pools[id] = std::make_unique<SparseSet<T>>();
            }
            return *static_cast<SparseSet<T>*>(m_pools[id].get());
        }

        /// 查找 T 的组件池，从未添加过该类组件时返回 nullptr（不会创建空池）
        template <typename T>
        SparseSet<T>* findPool()
        {
            const TypeId id = typeId<T>();
            if (id >= m_pools.size() || !m_pools[id])
            {
                return nullptr;
            }
            return static_cast<SparseSet<T>*>(m_pools[id].get());
        }

        template <typename T>
        const SparseSet<T>* findPool() const
        {
            const TypeId id = typeId<T>();
            if (id >= m_pools.size() || !m_pools[id])
            {
                return nullptr;
            }
            return static_cast<const SparseSet<T>*>(m_pools[id].get());
        }

        std::vector<uint32_t> m_generations; // 每个槽位当前的代数
        std::vector<uint8_t>  m_alive;       // 每个槽位是否存活
        std::vector<uint32_t> m_freeList;    // 可复用的空闲槽位
        std::vector<std::unique_ptr<IComponentPool>> m_pools; // 按 TypeId 下标索引

        uint32_t m_aliveCount    = 0;
        uint32_t m_iterationLock = 0;
    };
} // namespace mye
