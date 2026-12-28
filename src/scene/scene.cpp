#include "scene/scene.h"

namespace mye
{
    GameObject Scene::createGameObject()
    {
        return GameObject(m_world, m_world.createEntity());
    }
} // namespace mye
