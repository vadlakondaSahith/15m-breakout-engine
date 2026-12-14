#include "TestFramework.h"
#include <iostream>

int main() {
    const std::vector<trading_test::TestCase>& tests = trading_test::registry();
    int passed = 0;
    int failed = 0;

    std::cout << "Running " << tests.size() << " automated tests...\n";
    for (size_t i = 0; i < tests.size(); ++i) {
        try {
            tests[i].fn();
            ++passed;
            std::cout << "  [PASS] " << tests[i].name << "\n";
        } catch (const std::exception& ex) {
            ++failed;
            std::cout << "  [FAIL] " << tests[i].name << " -> " << ex.what() << "\n";
        } catch (...) {
            ++failed;
            std::cout << "  [FAIL] " << tests[i].name << " -> Unknown exception\n";
        }
    }

    std::cout << "\nSummary: " << passed << " passed, " << failed << " failed (Total: "
              << tests.size() << ")\n";
    return failed == 0 ? 0 : 1;
}
