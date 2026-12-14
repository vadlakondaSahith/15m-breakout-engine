cmake_minimum_required(VERSION 3.12)
project(NiftySensexOrbFvgTradingSystem VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /EHsc)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -O2)
endif()

set(CORE_SOURCES
    src/TimeUtils.cpp
    src/Json.cpp
    src/Logger.cpp
    src/Config.cpp
    src/MarketData.cpp
    src/OpeningRange.cpp
    src/FairValueGap.cpp
    src/Strategy.cpp
    src/OptionsSelector.cpp
    src/RiskManager.cpp
    src/Backtester.cpp
    src/Analytics.cpp
)

add_library(trading_core STATIC ${CORE_SOURCES})
target_include_directories(trading_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(trading_system src/main.cpp)
target_link_libraries(trading_system PRIVATE trading_core)
set_target_properties(trading_system PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

enable_testing()

set(TEST_SOURCES
    tests/test_main.cpp
    tests/test_market_data.cpp
    tests/test_opening_range.cpp
    tests/test_fvg.cpp
    tests/test_strategy.cpp
    tests/test_risk_manager.cpp
    tests/test_backtester.cpp
)

add_executable(trading_tests ${TEST_SOURCES})
target_link_libraries(trading_tests PRIVATE trading_core)
target_include_directories(trading_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
set_target_properties(trading_tests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_test(NAME AllTradingTests COMMAND trading_tests)
