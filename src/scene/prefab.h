#pragma once

#include "ecs/world.h"
#include "scene/game_object.h"
#include "scene/scene.h"

#include <cstddef>
#include <functional>
#include <type_traits>
#include <utility>
#include <vector>

namespace mye
{
    /// Prefab：一组组件的"模板"，可以反复实例化出多个拥有同样组件组合的 GameObject。
    ///
    /// 用法：
    ///     Prefab bullet;
    ///     bullet.add(Position{ 0, 0 }).add(Velocity{ 10, 0 });
    ///     GameObject b1 = bullet.instantiate(scene);   // 每个实例拿到独立的组件副本
    ///     GameObject b2 = bullet.instantiate(scene);
    ///
    /// 同一个组件类型在 Prefab 里加多次时，后加的会覆盖先加的（与 World::emplace 语义一致）。
    /// 组件必须是可拷贝的纯数据结构体：每次实例化都会拷贝一份，保证各实例互不影响。
    class Prefab
    {
    public:
        /// 往模板里加一个组件（按值保存一份副本）
        template <typename T>
        Prefab& add(T value)
        {
            static_assert(std::is_copy_constructible_v<T>,
                          "Prefab::add requires copy-constructible component types");
            m_ops.emplace_back([value](World& world, EntityId e) {
                world.emplace<T>(e, value); // 每次实例化都拷贝，而不是 move 走模板里的那份
            });
            return *this;
        }

        /// 往模板里加一个默认构造的组件
        template <typename T>
        Prefab& emplace()
        {
            m_ops.emplace_back([](World& world, EntityId e) { world.emplace<T>(e); });
            return *this;
        }

        /// 在场景里实例化：创建一个 GameObject，并把模板中的组件逐个挂上去
        GameObject instantiate(Scene& scene) const
        {
            GameObject go = scene.createGameObject();
            const EntityId id = go.id();
            World& world = scene.world();
            for (const auto& op : m_ops)
            {
                op(world, id);
            }
            return go;
        }

        bool   empty() const noexcept { return m_ops.empty(); }
        std::size_t size() const noexcept { return m_ops.size(); }

    private:
        /// 每个操作 = "把某种组件挂到某实体上"；类型擦除方式与 CommandBuffer 一致
        std::vector<std::function<void(World&, EntityId)>> m_ops;
    };
} // namespace mye
