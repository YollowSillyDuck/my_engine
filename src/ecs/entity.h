#pragma once

#include <cstdint>
#include <functional>

namespace mye
{
    /// 无效槽位标记
    inline constexpr uint32_t kInvalidIndex = 0xFFFFFFFFu;

    /// 实体句柄：槽位下标 index + 代数 generation，合成 64 位整数。
    /// 槽位被销毁回收再分配时 generation 自增，于是旧的 EntityId 自然失效，
    /// 不会误伤复用该槽位的新实体（这是 ECS 防悬空句柄的关键）。
    struct EntityId
    {
        uint32_t index      = kInvalidIndex;
        uint32_t generation = 0;

        bool isValid() const noexcept { return index != kInvalidIndex; }

        uint64_t raw() const noexcept
        {
            return (static_cast<uint64_t>(generation) << 32) | index;
        }

        bool operator==(const EntityId& other) const noexcept
        {
            return index == other.index && generation == other.generation;
        }

        bool operator!=(const EntityId& other) const noexcept
        {
            return !(*this == other);
        }
    };

    inline constexpr EntityId kInvalidEntity{};

    struct EntityIdHash
    {
        size_t operator()(EntityId e) const noexcept
        {
            return std::hash<uint64_t>{}(e.raw());
        }
    };
} // namespace mye
