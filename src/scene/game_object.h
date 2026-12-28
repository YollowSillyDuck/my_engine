#pragma once

#include "ecs/world.h"

#include <cassert>
#include <utility>

namespace mye
{
    /// GameObject：World 上一个实体的轻量句柄。
    ///
    /// 它不拥有实体、也不拥有 World —— 只是把 "World 指针 + EntityId" 打包起来，
    /// 让你能写 go.add<Position>({1, 2}).add<Velocity>({3, 4}); 这样的链式拼装。
    ///
    /// 语义与 World / EntityId 完全一致：
    ///   - 拷贝 GameObject 只是复制句柄，不是复制实体；
    ///   - 实体被销毁后，所有指向它的副本 isValid() 都变为 false（generation 校验生效）。
    /// 注意：句柄保存的是 World 裸指针，因此 GameObject 的存活期不能超过 Scene / World。
    class GameObject
    {
    public:
        GameObject() = default;
        GameObject(World& world, EntityId id) noexcept : m_world(&world), m_id(id) {}

        EntityId id() const noexcept { return m_id; }
        World*   world() const noexcept { return m_world; }

        /// 句柄是否仍指向一个存活实体（未初始化或实体已销毁时为 false）
        bool isValid() const noexcept { return m_world != nullptr && m_world->isAlive(m_id); }

        // ---------------- 组件拼装（链式） ----------------
        /// 添加或覆盖组件，返回 *this 以支持链式调用
        template <typename T>
        GameObject& add(T value)
        {
            assert(m_world != nullptr && "GameObject::add: invalid handle");
            m_world->add<T>(m_id, std::move(value));
            return *this;
        }

        /// 就地构造组件（等价于 World::emplace 的句柄版本）
        template <typename T, typename... Args>
        GameObject& emplace(Args&&... args)
        {
            assert(m_world != nullptr && "GameObject::emplace: invalid handle");
            m_world->emplace<T>(m_id, std::forward<Args>(args)...);
            return *this;
        }

        /// 移除组件，返回 *this 以支持链式调用
        template <typename T>
        GameObject& remove()
        {
            assert(m_world != nullptr && "GameObject::remove: invalid handle");
            m_world->remove<T>(m_id);
            return *this;
        }

        template <typename T>
        bool has() const
        {
            return m_world != nullptr && m_world->has<T>(m_id);
        }

        template <typename T>
        T* tryGet()
        {
            return m_world == nullptr ? nullptr : m_world->tryGet<T>(m_id);
        }

        template <typename T>
        const T* tryGet() const
        {
            return m_world == nullptr ? nullptr : m_world->tryGet<T>(m_id);
        }

        template <typename T>
        T& get()
        {
            assert(m_world != nullptr && "GameObject::get: invalid handle");
            return m_world->get<T>(m_id);
        }

        template <typename T>
        const T& get() const
        {
            assert(m_world != nullptr && "GameObject::get: invalid handle");
            return m_world->get<T>(m_id);
        }

        // ---------------- 生命周期 ----------------
        /// 销毁实体（幂等），之后本句柄及其所有副本都失效
        void destroy()
        {
            if (m_world != nullptr)
            {
                m_world->destroyEntity(m_id);
            }
        }

        bool operator==(const GameObject& other) const noexcept
        {
            return m_world == other.m_world && m_id == other.m_id;
        }

        bool operator!=(const GameObject& other) const noexcept { return !(*this == other); }

    private:
        World*   m_world = nullptr;
        EntityId m_id    = kInvalidEntity;
    };
} // namespace mye
