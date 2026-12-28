#pragma once

#include <cstdio>
#include <exception>
#include <functional>
#include <utility>
#include <vector>

/// 极简零依赖测试框架：每个 MYE_TEST(name) 定义一个测试用例，MYE_EXPECT(cond) 做断言检查。
namespace mye_test
{
    struct TestCase
    {
        const char*           name;
        std::function<void()> fn;
    };

    inline std::vector<TestCase>& registry()
    {
        static std::vector<TestCase> tests;
        return tests;
    }

    inline int& currentFailureCount()
    {
        static int failures = 0;
        return failures;
    }

    inline void reportFailure(const char* file, int line, const char* expr)
    {
        ++currentFailureCount();
        std::printf("    FAIL %s(%d): %s\n", file, line, expr);
    }

    struct Registrar
    {
        Registrar(const char* name, std::function<void()> fn)
        {
            registry().push_back(TestCase{ name, std::move(fn) });
        }
    };

    inline int runAll()
    {
        int totalFailed = 0;
        for (const TestCase& test : registry())
        {
            currentFailureCount() = 0;
            std::printf("[ RUN  ] %s\n", test.name);
            try
            {
                test.fn();
            }
            catch (const std::exception& ex)
            {
                ++currentFailureCount();
                std::printf("    FAIL uncaught exception: %s\n", ex.what());
            }
            catch (...)
            {
                ++currentFailureCount();
                std::printf("    FAIL uncaught unknown exception\n");
            }

            if (currentFailureCount() == 0)
            {
                std::printf("[  OK  ] %s\n", test.name);
            }
            else
            {
                std::printf("[ FAIL ] %s (%d checks failed)\n", test.name, currentFailureCount());
                totalFailed += currentFailureCount();
            }
        }

        std::printf("----------------------------------------\n");
        if (totalFailed == 0)
        {
            std::printf("All %d tests passed.\n", static_cast<int>(registry().size()));
            return 0;
        }
        std::printf("%d check(s) failed.\n", totalFailed);
        return 1;
    }
} // namespace mye_test

#define MYE_TEST(name)                                 \
    static void name();                                \
    static mye_test::Registrar g_registrar_##name(#name, name); \
    static void name()

#define MYE_EXPECT(cond)                                    \
    do                                                      \
    {                                                       \
        if (!(cond))                                        \
        {                                                   \
            mye_test::reportFailure(__FILE__, __LINE__, #cond); \
        }                                                   \
    } while (0)
