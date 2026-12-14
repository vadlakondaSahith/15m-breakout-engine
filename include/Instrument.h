#ifndef TRADING_INSTRUMENT_H
#define TRADING_INSTRUMENT_H

#include <string>
#include <vector>

namespace trading {

enum class InstrumentId {
    UNKNOWN = 0,
    NIFTY = 1,
    SENSEX = 2
};

inline std::string instrumentToString(InstrumentId id) {
    switch (id) {
        case InstrumentId::NIFTY:  return "NIFTY";
        case InstrumentId::SENSEX: return "SENSEX";
        default:                   return "UNKNOWN";
    }
}

inline InstrumentId stringToInstrument(const std::string& s) {
    if (s == "NIFTY" || s == "NIFTY 50" || s == "NIFTY50") return InstrumentId::NIFTY;
    if (s == "SENSEX" || s == "BSE SENSEX") return InstrumentId::SENSEX;
    return InstrumentId::UNKNOWN;
}

enum class ExpiryPreference {
    WEEKLY_CURRENT = 0,
    WEEKLY_NEXT = 1,
    MONTHLY = 2
};

enum class StrikeSelection {
    ATM = 0,
    ITM_1 = 1,
    ITM_2 = 2,
    OTM_1 = 3,
    OTM_2 = 4
};

struct ChargesConfig {
    double brokerage_per_order = 20.0;      // Flat INR per executed order (entry + exit = 2 orders)
    double stt_sell_percent = 0.0625;       // Securities Transaction Tax on sell value (%)
    double exchange_txn_percent = 0.0495;   // Exchange transaction charge on turnover (%)
    double sebi_turnover_percent = 0.0001;  // SEBI turnover fee (%)
    double stamp_duty_buy_percent = 0.003;  // Stamp duty on buy value (%)
    double gst_percent = 18.0;              // GST on (brokerage + exchange + SEBI) (%)
    double slippage_points = 0.5;           // Option premium slippage per side (points)
};

// Effective-dated contract specification for accurate historical lot-size/strike-step lookup
struct ContractSpecPeriod {
    std::string underlying;
    std::string effective_from; // YYYY-MM-DD (inclusive)
    std::string effective_to;   // YYYY-MM-DD (inclusive, or empty for open-ended)
    int lot_size = 0;
    double strike_step = 0.0;
    std::vector<std::string> expiry_schedule; // Optional explicit YYYY-MM-DD expiry dates
};

struct ResolvedContractSpec {
    bool found_effective_spec = false;
    int lot_size = 0;
    double strike_step = 0.0;
    std::vector<std::string> expiry_schedule;
    std::string warning;
};

struct InstrumentConfig {
    InstrumentId id = InstrumentId::UNKNOWN;
    std::string symbol;
    std::string display_name;
    std::string exchange;

    int lot_size = 75;                  // Fallback default when historical spec table is missing
    double strike_step = 50.0;          // 50 for NIFTY, 100 for SENSEX
    ExpiryPreference expiry_preference = ExpiryPreference::WEEKLY_CURRENT;
    StrikeSelection strike_selection = StrikeSelection::ATM;
    std::string option_symbol_format = "{UNDERLYING}_{EXPIRY}_{STRIKE}_{TYPE}";
    std::string premium_data_source = "csv_option_chain";

    std::vector<ContractSpecPeriod> contract_specifications;

    std::string data_1m_path;
    std::string data_15m_path;
    std::string options_data_path;
    bool is_synthetic_data = false;

    ChargesConfig charges;

    ResolvedContractSpec resolveSpecForDate(const std::string& trade_date) const {
        ResolvedContractSpec res;
        for (size_t i = 0; i < contract_specifications.size(); ++i) {
            const ContractSpecPeriod& sp = contract_specifications[i];
            if (!sp.underlying.empty() && sp.underlying != symbol) continue;
            if (!sp.effective_from.empty() && trade_date < sp.effective_from) continue;
            if (!sp.effective_to.empty() && trade_date > sp.effective_to) continue;
            res.found_effective_spec = true;
            res.lot_size = sp.lot_size > 0 ? sp.lot_size : lot_size;
            res.strike_step = sp.strike_step > 0.0 ? sp.strike_step : strike_step;
            res.expiry_schedule = sp.expiry_schedule;
            return res;
        }
        res.found_effective_spec = false;
        res.lot_size = lot_size;
        res.strike_step = strike_step;
        res.warning = "Missing historical contract specification for " + symbol + " on " + trade_date +
                      "; using fallback default lot_size=" + std::to_string(lot_size) +
                      ", strike_step=" + std::to_string(static_cast<long long>(strike_step)) +
                      " (P&L accuracy unverified)";
        return res;
    }
};

} // namespace trading

#endif // TRADING_INSTRUMENT_H
