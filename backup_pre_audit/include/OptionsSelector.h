#ifndef TRADING_OPTIONS_SELECTOR_H
#define TRADING_OPTIONS_SELECTOR_H

#include "Candle.h"
#include "Config.h"
#include "Instrument.h"
#include "Signal.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace trading {

struct SelectedOptionContract {
    bool has_historical_premium = false;
    std::string underlying;
    std::string symbol;
    std::string expiry;
    double strike = 0.0;
    OptionType option_type = OptionType::NONE;
    int lot_size = 0;

    // Populated only when historical option data is available at entry timestamp
    double entry_premium = 0.0;
    double option_sl_price = 0.0;
    double option_target_price = 0.0;
    std::string note;
};

class OptionsSelector {
public:
    OptionsSelector(const InstrumentConfig& inst_config,
                    const StrategyConfig& strategy_config);

    // Indexes historical option candles by symbol and timestamp for fast lookup.
    void loadHistoricalOptions(const std::vector<OptionCandle>& option_candles);

    bool hasHistoricalData() const { return !by_symbol_.empty(); }

    // Computes target strike according to ATM/ITM/OTM configuration and strike_step.
    double computeTargetStrike(double spot_price, OptionType type) const;

    // Selects the appropriate option contract at signal timestamp.
    // Never fabricates option premiums when historical data is missing.
    SelectedOptionContract selectContract(const TradeSignal& signal) const;

    // Looks up an option candle for a given contract symbol at an exact bar timestamp.
    const OptionCandle* findOptionCandle(const std::string& symbol, int64_t bar_timestamp) const;

    // Computes realistic Indian F&O transaction costs (brokerage + STT + exchange + SEBI + stamp + GST).
    double computeTransactionCharges(double entry_premium,
                                     double exit_premium,
                                     int total_quantity) const;

private:
    InstrumentConfig inst_config_;
    StrategyConfig strategy_config_;

    struct ContractMeta {
        std::string symbol;
        std::string expiry;
        double strike = 0.0;
        OptionType option_type = OptionType::NONE;
    };

    // symbol -> (timestamp -> OptionCandle)
    std::map<std::string, std::map<int64_t, OptionCandle> > by_symbol_;
    std::vector<ContractMeta> contracts_;

    std::string formatConceptualSymbol(const std::string& date_str,
                                         double strike,
                                         OptionType type) const;
};

} // namespace trading

#endif // TRADING_OPTIONS_SELECTOR_H
