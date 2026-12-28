#pragma once

#include "ecs/world.h"
#include "scene/game_object.h"

#include <cstddef>
#include <utility>

namespace mye
{
    /// Scene：拥有一张 World，提供 GameObject 工厂与面向 GameObject 的查询。
    ///
    /// 禁止拷贝与移动：GameObject 内部保存的是 &scene.world() 指针，
    /// 如果 Scene 被移动，旧指针会悬空，因此干脆从类型层面堵掉。
    class Scene
    {
    public:
        Scene() = default;
        Scene(const Scene&)            = delete;
        Scene& operator=(const Scene&) = delete;
        Scene(Scene&&)                 = delete;
        Scene& operator=(Scene&&)      = delete;

        World&       world() noexcept { return m_world; }
        const World& world() const noexcept { return m_world; }

        /// 创建一个空 GameObject（尚未挂任何组件）
        GameObject createGameObject();

        /// 当前存活的 GameObject 数量
        std::size_t gameObjectCount() const noexcept { return m_world.entityCount(); }

        /// 对同时拥有 Ts... 的每个 GameObject 调用 fn(GameObject, Ts&...)。
        /// 遍历期间同样禁止结构变更（World 的迭代锁会拦截），需要增删请配合 CommandBuffer。
        template <typename... Ts, typename Fn>
        void each(Fn&& fn)
        {
            m_world.each<Ts...>([this, &fn](EntityId e, Ts&... comps) {
                fn(GameObject(m_world, e), comps...);
            });
        }

    private:
        World m_world;
    };
} // namespace mye
