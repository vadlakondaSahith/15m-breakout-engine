#ifndef TRADING_TEST_FRAMEWORK_H
#define TRADING_TEST_FRAMEWORK_H

#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace trading_test {

struct TestCase {
    std::string name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int registerTest(const char* name, void (*fn)()) {
    registry().push_back(TestCase{name, fn});
    return 0;
}

class AssertionFailure : public std::runtime_error {
public:
    explicit AssertionFailure(const std::string& msg) : std::runtime_error(msg) {}
};

inline void assertTrue(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::ostringstream oss;
        oss << file << ":" << line << " Assertion failed: " << expr;
        throw AssertionFailure(oss.str());
    }
}

inline void assertNear(double a, double b, double tol, const char* expr_a, const char* expr_b, const char* file, int line) {
    if (std::fabs(a - b) > tol) {
        std::ostringstream oss;
        oss << file << ":" << line << " Expected " << expr_a << " (" << a << ") ~= "
            << expr_b << " (" << b << ") within " << tol;
        throw AssertionFailure(oss.str());
    }
}

template <typename A, typename B>
inline void assertEq(const A& a, const B& b, const char* expr_a, const char* expr_b, const char* file, int line) {
    if (!(a == b)) {
        std::ostringstream oss;
        oss << file << ":" << line << " Expected " << expr_a << " == " << expr_b;
        throw AssertionFailure(oss.str());
    }
}

} // namespace trading_test

#define TEST_CASE(name) \
    static void test_fn_##name(); \
    static int reg_##name = ::trading_test::registerTest(#name, &test_fn_##name); \
    static void test_fn_##name()

#define ASSERT_TRUE(cond) ::trading_test::assertTrue((cond), #cond, __FILE__, __LINE__)
#define ASSERT_FALSE(cond) ::trading_test::assertTrue(!(cond), "!(" #cond ")", __FILE__, __LINE__)
#define ASSERT_EQ(a, b) ::trading_test::assertEq((a), (b), #a, #b, __FILE__, __LINE__)
#define ASSERT_NEAR(a, b, tol) ::trading_test::assertNear((a), (b), (tol), #a, #b, __FILE__, __LINE__)

#endif // TRADING_TEST_FRAMEWORK_H
