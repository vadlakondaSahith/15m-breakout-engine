#ifndef TRADING_CONFIG_H
#define TRADING_CONFIG_H

#include "Instrument.h"
#include <string>
#include <vector>

namespace trading {

enum class TargetPolicy {
    FIRST_TARGET_WINS = 0,
    OPTION_PREMIUM_PRIORITY = 1,
    INDEX_STRUCTURAL_PRIORITY = 2,
    REQUIRE_BOTH_TARGETS = 3
};

enum class StopLossPolicy {
    BOTH_ACTIVE_FIRST_HIT = 0,
    OPTION_SL_ONLY = 1,
    INDEX_SL_ONLY = 2
};

enum class BreakoutFailureCondition {
    STOP_LOSS_EXECUTED = 0,
    ANY_NET_LOSS_EXIT = 1
};

enum class TimestampConvention {
    BAR_OPEN = 0,
    BAR_CLOSE = 1
};

enum class PositionSizingMode {
    FIXED_LOTS = 0,
    RISK_PER_TRADE = 1
};

enum class DuplicateTimestampPolicy {
    KEEP_FIRST = 0,
    KEEP_LAST = 1
};

enum class MissingOptionDataPolicy {
    ABORT_BACKTEST = 0,
    MARK_TRADE_UNRESOLVED = 1,
    NEXT_AVAILABLE_VALID_BAR = 2
};

struct StrategyConfig {
    // Session & Timezone
    std::string timezone = "Asia/Kolkata";
    std::string session_start = "09:15";
    std::string session_end = "15:30";
    int opening_range_minutes = 15;
    int confirmation_timeframe_minutes = 1;
    std::string last_entry_time = "15:00";
    std::string eod_square_off_time = "15:20";
    TimestampConvention timestamp_convention = TimestampConvention::BAR_OPEN;
    int input_tz_offset_minutes = 330; // +05:30 IST

    // Fair Value Gap Rules
    double min_fvg_points = 0.01;
    int max_entries_per_fvg = 2;
    bool count_only_winning_entries_toward_cap = false;
    bool require_fvg_after_breakout = true;
    bool invalidate_fvg_on_regime_change = true;

    // Initial Stop Loss & Targets
    double structural_sl_buffer_points = 0.0;
    double option_sl_points = 7.5;
    double option_target_points = 12.5;
    TargetPolicy target_policy = TargetPolicy::OPTION_PREMIUM_PRIORITY;
    StopLossPolicy sl_policy = StopLossPolicy::BOTH_ACTIVE_FIRST_HIT;
    bool require_previous_session_target = false;
    bool conservative_intrabar_execution = true;

    // Failed Breakout / Reversal Setup
    bool enable_failed_breakout = true;
    BreakoutFailureCondition failure_condition = BreakoutFailureCondition::STOP_LOSS_EXECUTED;

    // Risk Management
    double max_daily_loss = 5000.0;             // INR in options mode
    double max_daily_index_points_loss = 150.0; // Index points in signal-only mode
    int max_trades_per_day = 6;
    int max_consecutive_losses = 3;
    PositionSizingMode position_sizing_mode = PositionSizingMode::FIXED_LOTS;
    int fixed_lots = 1;
    double risk_per_trade = 1500.0;
    int max_lots = 10;
    bool prevent_duplicate_entries = true;

    // Data Handling
    DuplicateTimestampPolicy duplicate_timestamp_policy = DuplicateTimestampPolicy::KEEP_FIRST;
    MissingOptionDataPolicy missing_option_data_policy = MissingOptionDataPolicy::ABORT_BACKTEST;
    std::string reports_dir = "reports";
};

struct ValidationResult {
    bool valid = true;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

class ConfigLoader {
public:
    static bool loadStrategyConfig(const std::string& path,
                                   StrategyConfig& out_config,
                                   std::string& out_error);

    static bool loadInstrumentConfig(const std::string& path,
                                     InstrumentConfig& out_config,
                                     std::string& out_error);

    static ValidationResult validate(const StrategyConfig& strategy,
                                     const InstrumentConfig* instrument = nullptr);

    static std::string targetPolicyToString(TargetPolicy p);
    static std::string slPolicyToString(StopLossPolicy p);
    static std::string failureConditionToString(BreakoutFailureCondition c);
    static std::string expiryPrefToString(ExpiryPreference e);
    static std::string strikeSelectionToString(StrikeSelection s);
    static std::string missingOptionPolicyToString(MissingOptionDataPolicy p);
};

} // namespace trading

#endif // TRADING_CONFIG_H
