CXX      := clang++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -MMD -MP -Iinclude -Ithird_party -Itests/unit
LDFLAGS  :=

SRC := \
	src/accounting/pnl.cpp \
	src/accounting/portfolio.cpp \
	src/accounting/trade_gate.cpp \
	src/risk/risk_engine.cpp \
	src/strategy/strategy.cpp \
	src/strategy/momentum_strategy.cpp \
	src/strategy/mean_reversion_strategy.cpp \
	src/strategy/orderbook_imbalance_strategy.cpp \
	src/execution/order_manager.cpp \
	src/execution/gateway.cpp \
	src/market/market_data_feed.cpp \
	src/backtest/market_loader.cpp \
	src/backtest/matching_engine.cpp \
	src/backtest/round_trip_ledger.cpp \
	src/backtest/simulator.cpp \
	src/backtest/verdict_decider.cpp

OBJ := $(SRC:.cpp=.o)

BINS := bin/backtest bin/gen-market-data
TEST_SRC := tests/unit/*.cpp tests/property/*.cpp
TEST_OBJ := $(wildcard tests/*.cpp) $(wildcard tests/unit/*.cpp) $(wildcard tests/property/*.cpp)
TEST_OBJ := $(TEST_OBJ:.cpp=.o)
TEST_BIN := bin/run_tests

.PHONY: all clean test tools

all: $(BINS) $(TEST_BIN)

tools: all

# Generic object rule (matches src and both test subtrees).
%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(OBJ:.o=.d)
-include $(wildcard tests/*.d) $(wildcard tests/unit/*.d) $(wildcard tests/property/*.d)

bin/backtest: tools/backtest_cli.cpp $(OBJ)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) tools/backtest_cli.cpp $(OBJ) $(LDFLAGS) -o $@

bin/gen-market-data: tools/gen_market_data.cpp $(filter-out src/backtest/simulator.o,$(OBJ))
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) tools/gen_market_data.cpp $(filter-out src/backtest/simulator.o,$(OBJ)) $(LDFLAGS) -o $@

bin/run_tests: $(TEST_OBJ) $(OBJ)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $(TEST_OBJ) $(OBJ) $(LDFLAGS) -o $@

test: $(TEST_BIN)
	./bin/run_tests

clean:
	rm -rf bin src/**/*.o tests/*.o
	find src -name '*.o' -delete
	find tests -name '*.o' -delete
	find src -name '*.d' -delete
	find tests -name '*.d' -delete
