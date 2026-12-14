#ifndef TRADING_STRATEGY_H
#define TRADING_STRATEGY_H

#include "Candle.h"
#include "Config.h"
#include "FairValueGap.h"
#include "OpeningRange.h"
#include "Signal.h"
#include <vector>

namespace trading {

enum class BreakoutState {
    INACTIVE = 0,
    CONFIRMED = 1,
    SUPERSEDED_BY_FAILURE = 2
};

enum class FailureState {
    INACTIVE = 0,
    ARMED = 1,
    CONFIRMED = 2
};

struct StrategyStepOutput {
    std::vector<TradeSignal> signals;
    std::vector<RejectedSignal> rejections;
    std::vector<FairValueGap> created_fvgs;
    bool or_just_established = false;
    bool regime_changed = false;
    SetupRegime new_regime = SetupRegime::NONE;
};

class OrbFvgStrategy {
public:
    OrbFvgStrategy(InstrumentId instrument, const StrategyConfig& config);

    void setAutoAggregate15m(bool enabled) { auto_aggregate_15m_ = enabled; }

    // Feeds a completed 1-minute candle chronologically.
    StrategyStepOutput on1mCandle(const Candle& candle_1m);

    // Feeds a completed 15-minute candle chronologically (use when 15m bars are supplied externally
    // or during unit tests; if auto_aggregate_15m is true, on1mCandle calls this automatically).
    StrategyStepOutput onCompleted15mCandle(const Candle& candle_15m);

    // Notifies strategy that an executed trade has closed so failed-breakout logic can evaluate.
    void notifyTradeClosed(SetupRegime trade_regime,
                           bool exited_via_stop_loss,
                           double net_pnl,
                           int64_t exit_timestamp);

    // Notifies strategy that a signal actually resulted in an executed entry on this FVG.
    void notifyEntryExecuted(int fvg_id);
    void notifyTradeOutcome(int fvg_id, bool is_winner);

    // Introspection for tests & reporting
    const OpeningRangeData& openingRange() const { return or_tracker_.data(); }
    SetupRegime activeRegime() const { return active_regime_; }
    BreakoutState bullishBreakoutState() const { return bullish_breakout_state_; }
    BreakoutState bearishBreakoutState() const { return bearish_breakout_state_; }
    FailureState bullishFailureState() const { return bullish_failure_state_; }
    FailureState bearishFailureState() const { return bearish_failure_state_; }
    const FvgTracker& fvgTracker() const { return fvg_tracker_; }
    bool hasPrevSession() const { return has_prev_session_; }
    double prevSessionHigh() const { return prev_session_high_; }
    double prevSessionLow() const { return prev_session_low_; }

private:
    InstrumentId instrument_;
    StrategyConfig config_;
    int session_start_min_;
    int session_end_min_;
    bool auto_aggregate_15m_;

    // Session tracking
    int current_day_key_;
    bool has_today_hl_;
    double today_high_;
    double today_low_;

    bool has_prev_session_;
    double prev_session_high_;
    double prev_session_low_;

    OpeningRangeTracker or_tracker_;
    FvgTracker fvg_tracker_;

    // Separate state machines
    BreakoutState bullish_breakout_state_;
    BreakoutState bearish_breakout_state_;
    FailureState bullish_failure_state_;
    FailureState bearish_failure_state_;

    int64_t bullish_failure_armed_ts_;
    int64_t bearish_failure_armed_ts_;

    SetupRegime active_regime_;
    int64_t regime_confirmed_ts_;

    // Internal 15m bar accumulator (when auto_aggregate_15m_ == true)
    bool has_agg_15m_;
    int agg_15m_bucket_;
    Candle agg_15m_;

    // Recent 1m candles strictly after active regime confirmation (for 3-candle FVG detection)
    std::vector<Candle> post_regime_1m_bars_;
    int next_signal_id_;

    void startNewSession(int day_key, const Candle& first_candle);
    void activateRegime(SetupRegime new_regime, int64_t confirmed_ts, StrategyStepOutput& out);
    void evaluate15mBar(const Candle& bar_15m, StrategyStepOutput& out);
    void validateAndEmitSignal(const FvgConfirmationEvent& evt, StrategyStepOutput& out);
};

} // namespace trading

#endif // TRADING_STRATEGY_H
