#ifndef TRADING_BACKTESTER_H
#define TRADING_BACKTESTER_H

#include "Config.h"
#include "FairValueGap.h"
#include "Logger.h"
#include "MarketData.h"
#include "OpeningRange.h"
#include "OptionsSelector.h"
#include "RiskManager.h"
#include "Signal.h"
#include "Strategy.h"
#include "Trade.h"
#include <vector>

namespace trading {

struct BacktestResult {
    InstrumentConfig instrument;
    StrategyConfig strategy_config;
    bool has_options_data = false;
    bool is_synthetic_data = false;

    std::vector<TradeRecord> trades;
    std::vector<RejectedSignal> rejected_signals;
    std::vector<OpeningRangeData> session_opening_ranges;
    std::vector<FairValueGap> detected_fvgs;

    size_t bars_1m_processed = 0;
    size_t bars_15m_processed = 0;
    size_t options_trades_count = 0;
    size_t signal_only_trades_count = 0;
};

class Backtester {
public:
    Backtester(const StrategyConfig& strategy_config, Logger* logger = nullptr);

    BacktestResult run(const MarketDataSet& dataset) const;

private:
    StrategyConfig config_;
    Logger* logger_;

    void finalizeTradeClose(TradeRecord& trade,
                            ExitReason reason,
                            int64_t exit_ts,
                            double exit_index_price,
                            double exit_option_premium,
                            const OptionsSelector& selector) const;
};

} // namespace trading

#endif // TRADING_BACKTESTER_H
