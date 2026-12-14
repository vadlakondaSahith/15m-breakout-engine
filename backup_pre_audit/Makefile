CXX ?= g++
CXXFLAGS ?= -std=c++14 -Wall -Wextra -Wpedantic -O2 -Iinclude -MMD -MP
LDFLAGS ?= -static -static-libgcc -static-libstdc++

BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj
BIN_DIR := $(BUILD_DIR)/bin

CORE_SRCS := \
	src/TimeUtils.cpp \
	src/Json.cpp \
	src/Logger.cpp \
	src/Config.cpp \
	src/MarketData.cpp \
	src/OpeningRange.cpp \
	src/FairValueGap.cpp \
	src/Strategy.cpp \
	src/OptionsSelector.cpp \
	src/RiskManager.cpp \
	src/Backtester.cpp \
	src/Analytics.cpp

TEST_SRCS := \
	tests/test_main.cpp \
	tests/test_market_data.cpp \
	tests/test_opening_range.cpp \
	tests/test_fvg.cpp \
	tests/test_strategy.cpp \
	tests/test_risk_manager.cpp \
	tests/test_backtester.cpp

CORE_OBJS := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(CORE_SRCS))
MAIN_OBJ := $(OBJ_DIR)/src/main.o
TEST_OBJS := $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(TEST_SRCS))
DEPS := $(CORE_OBJS:.o=.d) $(MAIN_OBJ:.o=.d) $(TEST_OBJS:.o=.d)

ifeq ($(OS),Windows_NT)
	EXE_EXT := .exe
	MKDIR_P = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
	RM_RF = if exist "$(subst /,\,$(1))" rmdir /s /q "$(subst /,\,$(1))"
else
	EXE_EXT :=
	MKDIR_P = mkdir -p "$(1)"
	RM_RF = rm -rf "$(1)"
endif

CLI_BIN := $(BIN_DIR)/trading_system$(EXE_EXT)
TEST_BIN := $(BIN_DIR)/trading_tests$(EXE_EXT)

.PHONY: all clean test run

all: $(CLI_BIN) $(TEST_BIN)

$(CLI_BIN): $(CORE_OBJS) $(MAIN_OBJ)
	@$(call MKDIR_P,$(BIN_DIR))
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TEST_BIN): $(CORE_OBJS) $(TEST_OBJS)
	@$(call MKDIR_P,$(BIN_DIR))
	$(CXX) $(CXXFLAGS) -Itests -o $@ $^ $(LDFLAGS)

$(OBJ_DIR)/src/%.o: src/%.cpp
	@$(call MKDIR_P,$(OBJ_DIR)/src)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/tests/%.o: tests/%.cpp
	@$(call MKDIR_P,$(OBJ_DIR)/tests)
	$(CXX) $(CXXFLAGS) -Itests -c $< -o $@

test: $(TEST_BIN)
	$(TEST_BIN)

run: $(CLI_BIN)
	$(CLI_BIN)

clean:
	$(call RM_RF,$(OBJ_DIR))
	$(call RM_RF,$(BIN_DIR))

-include $(DEPS)
