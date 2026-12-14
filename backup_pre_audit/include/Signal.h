#ifndef TRADING_SIGNAL_H
#define TRADING_SIGNAL_H

#include "Candle.h"
#include "FairValueGap.h"
#include "Instrument.h"
#include <cstdint>
#include <string>

namespace trading {

struct TradeSignal {
    int signal_id = 0;
    InstrumentId instrument = InstrumentId::UNKNOWN;
    int64_t timestamp = 0; // Confirmation candle close time

    SetupRegime regime = SetupRegime::NONE;
    OptionType option_type = OptionType::NONE; // CE for bullish, PE for bearish

    int fvg_id = 0;
    int entry_sequence_on_fvg = 1; // 1 = first entry, 2 = re-entry
    bool fvg_was_mitigated = false;

    double entry_index_price = 0.0;
    double index_structural_sl = 0.0;
    bool has_index_structural_target = false;
    double index_structural_target = 0.0; // Previous session high/low

    double fvg_lower = 0.0;
    double fvg_upper = 0.0;

    bool is_failed_breakout() const {
        return regime == SetupRegime::BULLISH_FAILED_BREAKOUT ||
               regime == SetupRegime::BEARISH_FAILED_BREAKOUT;
    }
};

struct RejectedSignal {
    int64_t timestamp = 0;
    InstrumentId instrument = InstrumentId::UNKNOWN;
    SetupRegime regime = SetupRegime::NONE;
    OptionType option_type = OptionType::NONE;
    int fvg_id = 0;
    double entry_index_price = 0.0;
    std::string stage; // "STRATEGY" or "RISK_MANAGER" or "OPTIONS_SELECTOR"
    std::string reason;
};

} // namespace trading

#endif // TRADING_SIGNAL_H
