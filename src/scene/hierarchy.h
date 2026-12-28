#pragma once

#include "ecs/world.h"

#include <algorithm>
#include <vector>

namespace mye
{
    /// 父子关系组件（纯数据）：
    ///   - 子节点挂一个 Parent{ parent }；
    ///   - 父节点挂一个 Children{ [child...] }（有子节点时自动创建/维护）。
    struct Parent
    {
        EntityId value = kInvalidEntity;
    };

    struct Children
    {
        std::vector<EntityId> value;
    };

    /// 层级关系工具函数（自由函数，不侵入 World/Scene）。
    ///
    /// 约定：通过本文件的 setParent / clearParent / destroySubtree 维护父子关系；
    /// 若绕过这些函数直接调用 world.destroyEntity(child)，父节点的 Children 里会
    /// 残留失效句柄（不会崩溃，但建议清理时用这里的接口）。
    namespace hierarchy
    {
        /// 取父节点；没有父节点或实体无效返回 kInvalidEntity
        inline EntityId parentOf(const World& world, EntityId child)
        {
            const Parent* parent = world.tryGet<Parent>(child);
            return parent == nullptr ? kInvalidEntity : parent->value;
        }

        /// 内部用：把 child 从 parent 的 Children 列表中移除（列表空了就把 Children 组件也删掉）
        inline void removeChildFromParent(World& world, EntityId parent, EntityId child)
        {
            if (!world.isAlive(parent))
            {
                return;
            }
            Children* children = world.tryGet<Children>(parent);
            if (children == nullptr)
            {
                return;
            }

            auto& list = children->value;
            list.erase(std::remove(list.begin(), list.end(), child), list.end());
            if (list.empty())
            {
                world.remove<Children>(parent);
            }
        }

        /// 解除 child 的父子关系（从父节点 Children 中移除，并删掉 child 的 Parent）
        inline void clearParent(World& world, EntityId child)
        {
            if (!world.isAlive(child))
            {
                return;
            }
            const EntityId oldParent = parentOf(world, child);
            if (oldParent.isValid() && world.isAlive(oldParent))
            {
                removeChildFromParent(world, oldParent, child);
            }
            world.remove<Parent>(child);
        }

        /// ancestor 是否是 node 的祖先（不包含 node 自身；沿父链向上查找）
        inline bool isAncestor(const World& world, EntityId ancestor, EntityId node)
        {
            if (!ancestor.isValid() || !node.isValid())
            {
                return false;
            }

            EntityId current = parentOf(world, node);
            // 防御异常数据：最多向上走 entityCount()+1 步，避免成环时死循环
            uint32_t guard = world.entityCount() + 1;
            while (current.isValid() && guard-- > 0)
            {
                if (current == ancestor)
                {
                    return true;
                }
                const Parent* parent = world.tryGet<Parent>(current);
                if (parent == nullptr)
                {
                    break;
                }
                current = parent->value;
            }
            return false;
        }

        /// 把 child 挂到 parent 下；parent 无效表示解除父子关系。
        /// 会先自动从旧父节点摘除；如果会形成环（parent 是 child 自己或后代）则拒绝并返回 false。
        inline bool setParent(World& world, EntityId child, EntityId parent)
        {
            if (!world.isAlive(child))
            {
                return false;
            }
            if (!parent.isValid() || parent == kInvalidEntity)
            {
                clearParent(world, child);
                return true;
            }
            if (!world.isAlive(parent) || child == parent)
            {
                return false;
            }
            // 不能挂到自己的后代下面（会成环）
            if (isAncestor(world, child, parent))
            {
                return false;
            }

            const EntityId oldParent = parentOf(world, child);
            if (oldParent == parent)
            {
                return true; // 已经是同一个父节点
            }
            if (oldParent.isValid())
            {
                removeChildFromParent(world, oldParent, child);
            }

            if (Parent* existing = world.tryGet<Parent>(child))
            {
                existing->value = parent;
            }
            else
            {
                world.emplace<Parent>(child, Parent{ parent });
            }

            Children* children = world.tryGet<Children>(parent);
            if (children != nullptr)
            {
                const auto& list = children->value;
                if (std::find(list.begin(), list.end(), child) == list.end())
                {
                    children->value.push_back(child);
                }
            }
            else
            {
                Children list;
                list.value.push_back(child);
                world.emplace<Children>(parent, std::move(list));
            }
            return true;
        }

        /// 递归销毁 root 及其所有后代（先销毁后代，再销毁 root）；会把 root 从它的父节点摘除
        inline void destroySubtree(World& world, EntityId root)
        {
            if (!world.isAlive(root))
            {
                return;
            }

            clearParent(world, root);

            // 拷贝一份子节点列表：销毁过程中会修改 root 的 Children 组件
            std::vector<EntityId> children;
            const Children*       component = world.tryGet<Children>(root);
            if (component != nullptr)
            {
                children = component->value;
            }

            for (EntityId child : children)
            {
                if (world.isAlive(child))
                {
                    destroySubtree(world, child);
                }
            }

            world.destroyEntity(root);
        }
    } // namespace hierarchy
} // namespace mye
