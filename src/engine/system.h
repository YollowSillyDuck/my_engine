#pragma once

#include "ecs/world.h"

namespace mye
{
    /// System：一段对 World 中"拥有某些组件的实体"批量执行的逻辑。
    ///
    /// 与组件只存数据、GameObject 只是句柄相反，行为全放在 System 里：
    /// 通过 world.each<Ts...>(...) 选出目标实体并修改它们的组件。
    /// System 本身不存储实体状态（状态放组件里），因此可以被多个场景复用。
    ///
    /// 生命周期由 SystemScheduler 驱动：
    ///   onStart   —— 注册进调度器后调用一次（分配资源、缓存引用等）
    ///   onUpdate  —— 每个固定步调用一次
    ///   onDestroy —— 调度器关闭时调用一次
    class System
    {
    public:
        virtual ~System() = default;

        /// 调试/日志用名称
        virtual const char* name() const noexcept { return "System"; }

        /// 启动时调用一次
        virtual void onStart(World& world) { (void)world; }

        /// 每个固定步调用一次；这是 System 必须实现的核心逻辑
        virtual void onUpdate(World& world, float deltaTime) = 0;

        /// 关闭时按执行顺序的逆序调用一次
        virtual void onDestroy(World& world) { (void)world; }

        /// 禁用后调度器在 update 时跳过它（onStart / onDestroy 仍然会调用）
        void setEnabled(bool enabled) noexcept { m_enabled = enabled; }
        bool isEnabled() const noexcept { return m_enabled; }

    private:
        bool m_enabled = true;
    };
} // namespace mye
