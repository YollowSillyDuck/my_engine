cmake_minimum_required(VERSION 3.16)

project(my_engine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- 核心库：纯标准库实现的 ECS 内核，不依赖 Piccolo、不依赖任何第三方库 ----
add_library(mye STATIC
    src/ecs/world.cpp
    src/scene/scene.cpp
    src/engine/engine.cpp
)

target_include_directories(mye PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

if(MSVC)
    target_compile_options(mye PRIVATE /W4 /utf-8)
else()
    target_compile_options(mye PRIVATE -Wall -Wextra)
endif()

# ---- 单元测试 ----
enable_testing()

add_executable(mye_tests
    tests/test_main.cpp
    tests/test_ecs.cpp
    tests/test_scene.cpp
    tests/test_engine.cpp
    tests/test_extras.cpp
)
target_link_libraries(mye_tests PRIVATE mye)

if(MSVC)
    target_compile_options(mye_tests PRIVATE /W4 /utf-8)
else()
    target_compile_options(mye_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME mye_tests COMMAND mye_tests)

# ---- 可运行示例：组件拼装 + 每帧查询 ----
add_executable(mye_quickstart
    examples/quickstart.cpp
)
target_link_libraries(mye_quickstart PRIVATE mye)

if(MSVC)
    target_compile_options(mye_quickstart PRIVATE /W4 /utf-8)
else()
    target_compile_options(mye_quickstart PRIVATE -Wall -Wextra)
endif()

# ---- 可运行示例：固定时间步主循环 + System 调度 ----
add_executable(mye_demo
    examples/demo.cpp
)
target_link_libraries(mye_demo PRIVATE mye)

if(MSVC)
    target_compile_options(mye_demo PRIVATE /W4 /utf-8)
else()
    target_compile_options(mye_demo PRIVATE -Wall -Wextra)
endif()
