#ifndef TRADING_OPTIONS_SELECTOR_H
#define TRADING_OPTIONS_SELECTOR_H

#include "Candle.h"
#include "Config.h"
#include "Instrument.h"
#include "Signal.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace trading {

struct SelectedOptionContract {
    bool has_historical_premium = false;
    bool selection_rejected = false;
    bool entry_candle_missing = false;
    std::string underlying;
    std::string symbol;
    std::string expiry;
    double strike = 0.0;
    double strike_step = 0.0;
    OptionType option_type = OptionType::NONE;
    int lot_size = 0;

    bool used_fallback_contract_spec = false;
    std::string spec_warning;

    double entry_premium = 0.0;
    double option_sl_price = 0.0;
    double option_target_price = 0.0;
    std::string note;
};

class OptionsSelector {
public:
    OptionsSelector(const InstrumentConfig& inst_config,
                    const StrategyConfig& strategy_config);

    // Indexes historical option candles by symbol and timestamp, filtering by underlying
    // and detecting conflicting or missing contract metadata.
    void loadHistoricalOptions(const std::vector<OptionCandle>& option_candles);

    bool hasHistoricalData() const { return !by_symbol_.empty(); }
    const std::vector<std::string>& metadataErrors() const { return metadata_errors_; }
    size_t excludedOtherUnderlyingCount() const { return excluded_other_underlying_; }

    // Computes target strike according to ATM/ITM/OTM configuration and strike_step.
    double computeTargetStrike(double spot_price, OptionType type, double strike_step) const;
    double computeTargetStrike(double spot_price, OptionType type) const;

    // Selects the appropriate option contract at signal timestamp.
    // Never fabricates option premiums and never substitutes arbitrary strikes/expiries.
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
        std::string underlying;
        std::string symbol;
        std::string expiry;
        double strike = 0.0;
        OptionType option_type = OptionType::NONE;
    };

    // symbol -> (timestamp -> OptionCandle)
    std::map<std::string, std::map<int64_t, OptionCandle> > by_symbol_;
    std::map<std::string, ContractMeta> contract_meta_by_symbol_;
    std::set<std::string> invalidated_symbols_;
    std::vector<ContractMeta> contracts_;
    std::vector<std::string> metadata_errors_;
    size_t excluded_other_underlying_ = 0;

    std::string formatConceptualSymbol(const std::string& date_str,
                                         double strike,
                                         OptionType type) const;
    static bool isValidDateString(const std::string& yyyymmdd);
    static std::string resolveTargetExpiry(const std::vector<std::string>& non_expired_sorted,
                                           const std::vector<std::string>& schedule,
                                           ExpiryPreference pref,
                                           const std::string& trade_date,
                                           std::string& out_error);
};

} // namespace trading

#endif // TRADING_OPTIONS_SELECTOR_H
