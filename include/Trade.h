#ifndef TRADING_TRADE_H
#define TRADING_TRADE_H

#include "Candle.h"
#include "FairValueGap.h"
#include "Instrument.h"
#include <cstdint>
#include <string>

namespace trading {

enum class ExecutionMode {
    OPTIONS_PREMIUM = 0,
    SIGNAL_ONLY_INDEX = 1
};

inline std::string executionModeToString(ExecutionMode m) {
    return m == ExecutionMode::OPTIONS_PREMIUM ? "OPTIONS_PREMIUM" : "SIGNAL_ONLY_INDEX";
}

enum class ExitReason {
    NONE = 0,
    OPTION_SL = 1,
    INDEX_STRUCTURAL_SL = 2,
    OPTION_TARGET = 3,
    INDEX_STRUCTURAL_TARGET = 4,
    BOTH_TARGETS_MET = 5,
    EOD_SQUARE_OFF = 6,
    END_OF_DATA = 7
};

inline std::string exitReasonToString(ExitReason r) {
    switch (r) {
        case ExitReason::OPTION_SL:               return "OPTION_SL";
        case ExitReason::INDEX_STRUCTURAL_SL:     return "INDEX_STRUCTURAL_SL";
        case ExitReason::OPTION_TARGET:           return "OPTION_TARGET";
        case ExitReason::INDEX_STRUCTURAL_TARGET: return "INDEX_STRUCTURAL_TARGET";
        case ExitReason::BOTH_TARGETS_MET:        return "BOTH_TARGETS_MET";
        case ExitReason::EOD_SQUARE_OFF:          return "EOD_SQUARE_OFF";
        case ExitReason::END_OF_DATA:             return "END_OF_DATA";
        default:                                  return "NONE";
    }
}

struct TradeRecord {
    int trade_id = 0;
    InstrumentId instrument = InstrumentId::UNKNOWN;
    ExecutionMode execution_mode = ExecutionMode::SIGNAL_ONLY_INDEX;

    SetupRegime regime = SetupRegime::NONE;
    OptionType option_type = OptionType::NONE;

    int fvg_id = 0;
    int entry_sequence_on_fvg = 1; // 1 = first entry, 2 = second entry
    bool fvg_was_mitigated = false;
    double fvg_lower = 0.0;
    double fvg_upper = 0.0;

    // Option Contract Metadata
    std::string option_symbol;
    std::string expiry;
    double strike = 0.0;
    int lots = 1;
    int lot_size = 1;

    // Timing
    int64_t entry_timestamp = 0;
    int64_t exit_timestamp = 0;
    int session_date_key = 0;

    // Prices & Separately Tracked Risk/Target Levels
    double entry_index_price = 0.0;
    double exit_index_price = 0.0;
    double index_structural_sl = 0.0;
    bool has_index_structural_target = false;
    double index_structural_target = 0.0;

    double entry_option_premium = 0.0;
    double exit_option_premium = 0.0;
    double option_premium_sl = 0.0;
    double option_premium_target = 0.0;

    // Conflict & Intrabar Tracking
    bool target_conflict_detected = false;
    std::string target_conflict_detail;
    bool conservative_intrabar_sl_assumed = false;
    bool option_target_reached_during_trade = false;
    bool index_target_reached_during_trade = false;

    // Missing option data tracking
    bool option_data_missing_at_entry = false;
    bool option_data_missing_during_trade = false;
    bool trade_unresolved_due_to_missing_data = false;
    int64_t missing_option_timestamp = 0;
    std::string missing_option_note;

    // Exit & P&L
    ExitReason exit_reason = ExitReason::NONE;
    double index_points_pnl = 0.0;      // Signed index movement in signal direction
    double option_points_pnl = 0.0;     // Exit premium - Entry premium
    double gross_pnl_inr = 0.0;
    double charges_inr = 0.0;
    double net_pnl_inr = 0.0;           // In OPTIONS_PREMIUM mode: actual INR P&L; in SIGNAL_ONLY: 0.0

    bool isStopLossExit() const {
        return exit_reason == ExitReason::OPTION_SL ||
               exit_reason == ExitReason::INDEX_STRUCTURAL_SL;
    }

    double primaryPnlMetric() const {
        return execution_mode == ExecutionMode::OPTIONS_PREMIUM ? net_pnl_inr : index_points_pnl;
    }

    bool isWinner() const { return primaryPnlMetric() > 0.0; }
    bool isLoser() const { return primaryPnlMetric() < 0.0; }
};

} // namespace trading

#endif // TRADING_TRADE_H
