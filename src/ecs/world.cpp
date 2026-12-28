#include "ecs/world.h"

namespace mye
{
    EntityId World::createEntity()
    {
        checkNotIterating("createEntity");

        uint32_t index = kInvalidIndex;
        if (!m_freeList.empty())
        {
            // 复用被销毁的槽位（generation 已在 destroyEntity 时自增过）
            index = m_freeList.back();
            m_freeList.pop_back();
        }
        else
        {
            // 开新槽位
            index = static_cast<uint32_t>(m_generations.size());
            m_generations.push_back(0);
            m_alive.push_back(0);
        }

        m_alive[index] = 1;
        ++m_aliveCount;
        return EntityId{ index, m_generations[index] };
    }

    void World::destroyEntity(EntityId e)
    {
        checkNotIterating("destroyEntity");
        if (!isAlive(e))
        {
            return;
        }

        // 移除该实体在所有组件池里的数据
        for (auto& pool : m_pools)
        {
            if (pool && pool->contains(e))
            {
                pool->remove(e);
            }
        }

        m_alive[e.index] = 0;
        ++m_generations[e.index]; // 旧句柄从此失效
        m_freeList.push_back(e.index);
        --m_aliveCount;
    }

    bool World::isAlive(EntityId e) const noexcept
    {
        return e.index < m_generations.size() && e.generation == m_generations[e.index] && m_alive[e.index] != 0;
    }

    void World::checkNotIterating(const char* what) const
    {
        (void)what;
        assert(m_iterationLock == 0 &&
               "World: cannot add/remove components or create/destroy entities inside each(); use CommandBuffer");
    }
} // namespace mye
