#pragma once

#include <cstdint>

namespace mye
{
    /// 每个类型对应的全局唯一编号，从 0 起递增。
    using TypeId = uint32_t;

    namespace detail
    {
        /// 非模板内联函数中的静态局部变量在整个程序内唯一（所有编译单元共享同一份计数器）。
        inline TypeId nextTypeId()
        {
            static TypeId counter = 0;
            return counter++;
        }
    } // namespace detail

    /// 编译期获取类型编号（首次调用时登记），不依赖 RTTI。
    /// 注意：不要把 cv 限定类型传给 typeId，寄存器只按裸类型 T 使用。
    template <typename T>
    TypeId typeId()
    {
        static const TypeId id = detail::nextTypeId();
        return id;
    }
} // namespace mye
