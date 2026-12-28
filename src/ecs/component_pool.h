#pragma once

#include "ecs/entity.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace mye
{
    /// 类型无关的组件池接口。
    /// World 用它统一做“销毁实体时清空该实体的全部组件”、“查询时比较池大小”等操作。
    class IComponentPool
    {
    public:
        virtual ~IComponentPool() = default;

        virtual uint32_t size() const = 0;
        virtual bool empty() const = 0;
        virtual EntityId entityAt(uint32_t denseIndex) const = 0;
        virtual bool contains(EntityId e) const = 0;
        virtual void remove(EntityId e) = 0;
    };

    /// Sparse Set 组件池（每个组件类型一个实例）：
    ///
    ///   m_dense    : 紧凑存放组件数据 [T, T, T ...]         —— 遍历时缓存友好
    ///   m_entities : 与 m_dense 一一对应的实体句柄           —— 由 dense 反查实体
    ///   m_sparse   : 实体 index -> dense 下标               —— O(1) 定位组件
    ///
    /// add / get / remove 全部 O(1)。remove 用“末尾元素顶替被删位置”保持 dense 连续。
    /// 组件 T 是纯数据结构体，不需要继承任何基类、也不需要虚函数。
    template <typename T>
    class SparseSet final : public IComponentPool
    {
    public:
        /// 添加或覆盖组件的值（若该实体已有此组件，则直接覆盖并返回引用）。
        template <typename... Args>
        T& emplace(EntityId e, Args&&... args)
        {
            uint32_t denseIndex = indexOf(e);
            if (denseIndex != kInvalidIndex)
            {
                m_dense[denseIndex] = T(std::forward<Args>(args)...);
                return m_dense[denseIndex];
            }

            if (e.index >= m_sparse.size())
            {
                m_sparse.resize(static_cast<size_t>(e.index) + 1, kInvalidIndex);
            }

            m_sparse[e.index] = static_cast<uint32_t>(m_dense.size());
            m_dense.emplace_back(std::forward<Args>(args)...);
            m_entities.push_back(e);
            return m_dense.back();
        }

        void remove(EntityId e) override
        {
            uint32_t denseIndex = indexOf(e);
            if (denseIndex == kInvalidIndex)
            {
                return;
            }

            uint32_t last = static_cast<uint32_t>(m_dense.size()) - 1;
            if (denseIndex != last)
            {
                // 把末尾元素搬到被删位置，保证 dense 依旧连续
                m_dense[denseIndex]       = std::move(m_dense[last]);
                m_entities[denseIndex]    = m_entities[last];
                m_sparse[m_entities[denseIndex].index] = denseIndex;
            }

            m_dense.pop_back();
            m_entities.pop_back();
            m_sparse[e.index] = kInvalidIndex;
        }

        T* tryGet(EntityId e)
        {
            uint32_t denseIndex = indexOf(e);
            return denseIndex == kInvalidIndex ? nullptr : &m_dense[denseIndex];
        }

        const T* tryGet(EntityId e) const
        {
            uint32_t denseIndex = indexOf(e);
            return denseIndex == kInvalidIndex ? nullptr : &m_dense[denseIndex];
        }

        bool contains(EntityId e) const override
        {
            return indexOf(e) != kInvalidIndex;
        }

        uint32_t size() const override
        {
            return static_cast<uint32_t>(m_dense.size());
        }

        bool empty() const override
        {
            return m_dense.empty();
        }

        EntityId entityAt(uint32_t denseIndex) const override
        {
            return m_entities[denseIndex];
        }

        /// 直接访问连续数组（后续写 System / 优化批量运算时用）
        std::vector<T>& data() { return m_dense; }
        const std::vector<T>& data() const { return m_dense; }
        const std::vector<EntityId>& entities() const { return m_entities; }

    private:
        /// 实体 index -> dense 下标；实体已销毁 / 代数不匹配 / 不在池中时返回 kInvalidIndex
        uint32_t indexOf(EntityId e) const
        {
            if (e.index >= m_sparse.size())
            {
                return kInvalidIndex;
            }

            uint32_t denseIndex = m_sparse[e.index];
            if (denseIndex == kInvalidIndex || denseIndex >= m_entities.size())
            {
                return kInvalidIndex;
            }

            // 校验代数：防止旧句柄读到复用槽位上的新组件
            if (m_entities[denseIndex] != e)
            {
                return kInvalidIndex;
            }

            return denseIndex;
        }

        std::vector<T>        m_dense;
        std::vector<EntityId> m_entities;
        std::vector<uint32_t> m_sparse;
    };
} // namespace mye
