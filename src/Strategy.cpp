#include "Strategy.h"
#include "TimeUtils.h"

namespace trading {

OrbFvgStrategy::OrbFvgStrategy(InstrumentId instrument, const StrategyConfig& config)
    : instrument_(instrument),
      config_(config),
      session_start_min_(555),
      session_end_min_(930),
      auto_aggregate_15m_(true),
      current_day_key_(0),
      has_today_hl_(false),
      today_high_(0.0),
      today_low_(0.0),
      has_prev_session_(false),
      prev_session_high_(0.0),
      prev_session_low_(0.0),
      or_tracker_(555, config.opening_range_minutes),
      fvg_tracker_(config.min_fvg_points,
                   config.max_entries_per_fvg,
                   config.count_only_winning_entries_toward_cap),
      bullish_breakout_state_(BreakoutState::INACTIVE),
      bearish_breakout_state_(BreakoutState::INACTIVE),
      bullish_failure_state_(FailureState::INACTIVE),
      bearish_failure_state_(FailureState::INACTIVE),
      bullish_failure_armed_ts_(0),
      bearish_failure_armed_ts_(0),
      active_regime_(SetupRegime::NONE),
      regime_confirmed_ts_(0),
      has_agg_15m_(false),
      agg_15m_bucket_(-1),
      next_signal_id_(1) {
    TimeUtils::parseHHMM(config_.session_start, session_start_min_);
    TimeUtils::parseHHMM(config_.session_end, session_end_min_);
    or_tracker_ = OpeningRangeTracker(session_start_min_, config_.opening_range_minutes);
}

void OrbFvgStrategy::startNewSession(int day_key, const Candle& first_candle) {
    if (current_day_key_ != 0 && has_today_hl_) {
        prev_session_high_ = today_high_;
        prev_session_low_ = today_low_;
        has_prev_session_ = true;
    }

    current_day_key_ = day_key;
    has_today_hl_ = false;
    today_high_ = 0.0;
    today_low_ = 0.0;

    DateTimeIST dt = TimeUtils::epochToIst(first_candle.timestamp);
    dt.hour = session_start_min_ / 60;
    dt.minute = session_start_min_ % 60;
    dt.second = 0;
    or_tracker_.resetForSession(day_key, TimeUtils::istToEpoch(dt));

    fvg_tracker_.reset();
    bullish_breakout_state_ = BreakoutState::INACTIVE;
    bearish_breakout_state_ = BreakoutState::INACTIVE;
    bullish_failure_state_ = FailureState::INACTIVE;
    bearish_failure_state_ = FailureState::INACTIVE;
    bullish_failure_armed_ts_ = 0;
    bearish_failure_armed_ts_ = 0;
    active_regime_ = SetupRegime::NONE;
    regime_confirmed_ts_ = 0;
    post_regime_1m_bars_.clear();
    has_agg_15m_ = false;
    agg_15m_bucket_ = -1;
}

void OrbFvgStrategy::activateRegime(SetupRegime new_regime,
                                    int64_t confirmed_ts,
                                    StrategyStepOutput& out) {
    if (active_regime_ != SetupRegime::NONE && active_regime_ != new_regime) {
        if (config_.invalidate_fvg_on_regime_change) {
            fvg_tracker_.invalidateByRegime(active_regime_);
        }
    }
    active_regime_ = new_regime;
    regime_confirmed_ts_ = confirmed_ts;
    post_regime_1m_bars_.clear();
    out.regime_changed = true;
    out.new_regime = new_regime;
}

void OrbFvgStrategy::evaluate15mBar(const Candle& bar_15m, StrategyStepOutput& out) {
    int bar_day = TimeUtils::istDateKey(bar_15m.timestamp);
    if (bar_day != current_day_key_) {
        startNewSession(bar_day, bar_15m);
    }

    int mod = TimeUtils::istMinutesOfDay(bar_15m.timestamp);
    if (mod < session_start_min_ || mod >= session_end_min_) {
        return;
    }

    // If this is the opening range 15m candle itself, establish OR and NEVER evaluate it for breakout.
    if (mod == session_start_min_) {
        if (!or_tracker_.isEstablished()) {
            or_tracker_.onCompleted15mCandle(bar_15m);
            out.or_just_established = true;
        }
        return;
    }

    if (!or_tracker_.isEstablished()) {
        return;
    }

    const OpeningRangeData& or_data = or_tracker_.data();
    const int64_t bar_close_ts = bar_15m.closeTimestamp();

    // 1. Check Failed Breakout confirmation first if armed
    if (config_.enable_failed_breakout) {
        if (bullish_failure_state_ == FailureState::ARMED &&
            bar_close_ts >= bullish_failure_armed_ts_ &&
            bar_15m.close < or_data.orh) {
            bullish_failure_state_ = FailureState::CONFIRMED;
            if (bullish_breakout_state_ == BreakoutState::CONFIRMED) {
                bullish_breakout_state_ = BreakoutState::SUPERSEDED_BY_FAILURE;
            }
            activateRegime(SetupRegime::BULLISH_FAILED_BREAKOUT, bar_close_ts, out);
            return;
        }

        if (bearish_failure_state_ == FailureState::ARMED &&
            bar_close_ts >= bearish_failure_armed_ts_ &&
            bar_15m.close > or_data.orl) {
            bearish_failure_state_ = FailureState::CONFIRMED;
            if (bearish_breakout_state_ == BreakoutState::CONFIRMED) {
                bearish_breakout_state_ = BreakoutState::SUPERSEDED_BY_FAILURE;
            }
            activateRegime(SetupRegime::BEARISH_FAILED_BREAKOUT, bar_close_ts, out);
            return;
        }
    }

    // 2. Check standard Bullish Breakout: completed 15m candle closes strictly ABOVE ORH
    if (bullish_breakout_state_ == BreakoutState::INACTIVE && bar_15m.close > or_data.orh) {
        // Avoid contradictory simultaneous regime if bearish failure is already confirmed
        if (active_regime_ == SetupRegime::NONE) {
            bullish_breakout_state_ = BreakoutState::CONFIRMED;
            activateRegime(SetupRegime::BULLISH_BREAKOUT, bar_close_ts, out);
            return;
        }
    }

    // 3. Check standard Bearish Breakout: completed 15m candle closes strictly BELOW ORL
    if (bearish_breakout_state_ == BreakoutState::INACTIVE && bar_15m.close < or_data.orl) {
        if (active_regime_ == SetupRegime::NONE) {
            bearish_breakout_state_ = BreakoutState::CONFIRMED;
            activateRegime(SetupRegime::BEARISH_BREAKOUT, bar_close_ts, out);
            return;
        }
    }
}

void OrbFvgStrategy::validateAndEmitSignal(const FvgConfirmationEvent& evt,
                                           StrategyStepOutput& out) {
    OptionType opt_type = (evt.direction == FvgDirection::BULLISH) ? OptionType::CE : OptionType::PE;
    double entry_price = evt.confirmation_close_price;

    double structural_sl = (evt.direction == FvgDirection::BULLISH)
                               ? (evt.fvg_lower - config_.structural_sl_buffer_points)
                               : (evt.fvg_upper + config_.structural_sl_buffer_points);

    // Sanity check structural SL side
    if ((evt.direction == FvgDirection::BULLISH && structural_sl >= entry_price) ||
        (evt.direction == FvgDirection::BEARISH && structural_sl <= entry_price)) {
        RejectedSignal rej;
        rej.timestamp = evt.confirmation_timestamp;
        rej.instrument = instrument_;
        rej.regime = evt.regime;
        rej.option_type = opt_type;
        rej.fvg_id = evt.fvg_id;
        rej.entry_index_price = entry_price;
        rej.stage = "STRATEGY";
        rej.reason = "Invalid structural stop loss side relative to entry price";
        out.rejections.push_back(rej);
        return;
    }

    bool has_struct_target = false;
    double struct_target = 0.0;

    if (has_prev_session_) {
        has_struct_target = true;
        struct_target = (evt.direction == FvgDirection::BULLISH) ? prev_session_high_ : prev_session_low_;

        // Rule: If structural target is already passed or on the wrong side of the entry, reject setup.
        bool invalid_target = (evt.direction == FvgDirection::BULLISH)
                                  ? (entry_price >= struct_target)
                                  : (entry_price <= struct_target);
        if (invalid_target) {
            RejectedSignal rej;
            rej.timestamp = evt.confirmation_timestamp;
            rej.instrument = instrument_;
            rej.regime = evt.regime;
            rej.option_type = opt_type;
            rej.fvg_id = evt.fvg_id;
            rej.entry_index_price = entry_price;
            rej.stage = "STRATEGY";
            rej.reason = (evt.direction == FvgDirection::BULLISH)
                             ? "Previous-session structural target (PDH) already passed or on wrong side of entry"
                             : "Previous-session structural target (PDL) already passed or on wrong side of entry";
            out.rejections.push_back(rej);
            return;
        }
    } else if (config_.require_previous_session_target) {
        RejectedSignal rej;
        rej.timestamp = evt.confirmation_timestamp;
        rej.instrument = instrument_;
        rej.regime = evt.regime;
        rej.option_type = opt_type;
        rej.fvg_id = evt.fvg_id;
        rej.entry_index_price = entry_price;
        rej.stage = "STRATEGY";
        rej.reason = "Previous-session structural target unavailable";
        out.rejections.push_back(rej);
        return;
    }

    TradeSignal sig;
    sig.signal_id = next_signal_id_++;
    sig.instrument = instrument_;
    sig.timestamp = evt.confirmation_timestamp;
    sig.regime = evt.regime;
    sig.option_type = opt_type;
    sig.fvg_id = evt.fvg_id;
    sig.entry_sequence_on_fvg = evt.entry_sequence_on_fvg;
    sig.fvg_was_mitigated = evt.was_previously_mitigated;
    sig.entry_index_price = entry_price;
    sig.index_structural_sl = structural_sl;
    sig.has_index_structural_target = has_struct_target;
    sig.index_structural_target = struct_target;
    sig.fvg_lower = evt.fvg_lower;
    sig.fvg_upper = evt.fvg_upper;

    out.signals.push_back(sig);
}

StrategyStepOutput OrbFvgStrategy::onCompleted15mCandle(const Candle& candle_15m) {
    StrategyStepOutput out;
    evaluate15mBar(candle_15m, out);
    return out;
}

StrategyStepOutput OrbFvgStrategy::on1mCandle(const Candle& candle_1m) {
    StrategyStepOutput out;

    int day_key = TimeUtils::istDateKey(candle_1m.timestamp);
    if (day_key != current_day_key_) {
        startNewSession(day_key, candle_1m);
    }

    int mod = TimeUtils::istMinutesOfDay(candle_1m.timestamp);
    if (mod < session_start_min_ || mod >= session_end_min_) {
        return out;
    }

    // Track session high/low for NEXT trading day's previous-session target
    if (!has_today_hl_) {
        today_high_ = candle_1m.high;
        today_low_ = candle_1m.low;
        has_today_hl_ = true;
    } else {
        if (candle_1m.high > today_high_) today_high_ = candle_1m.high;
        if (candle_1m.low < today_low_) today_low_ = candle_1m.low;
    }

    // Update Opening Range tracker
    bool was_established = or_tracker_.isEstablished();
    or_tracker_.on1mCandle(candle_1m);
    if (!was_established && or_tracker_.isEstablished()) {
        out.or_just_established = true;
    }

    // Step 1: Process active regime FVG retests/confirmations & new FVG formation
    // strictly AFTER opening range is established and AFTER breakout confirmation.
    if (or_tracker_.isEstablished() && active_regime_ != SetupRegime::NONE &&
        candle_1m.timestamp >= regime_confirmed_ts_) {

        FvgDirection target_dir =
            (active_regime_ == SetupRegime::BULLISH_BREAKOUT ||
             active_regime_ == SetupRegime::BEARISH_FAILED_BREAKOUT)
                ? FvgDirection::BULLISH
                : FvgDirection::BEARISH;

        // First evaluate existing FVGs for retests/confirmations on this bar
        std::vector<FvgConfirmationEvent> confirmations =
            fvg_tracker_.processBarForConfirmations(candle_1m, active_regime_, target_dir);
        for (size_t i = 0; i < confirmations.size(); ++i) {
            validateAndEmitSignal(confirmations[i], out);
        }

        // Then append bar to post-regime buffer and check 3-candle FVG creation at c3 close
        post_regime_1m_bars_.push_back(candle_1m);
        if (post_regime_1m_bars_.size() >= 3) {
            size_t n = post_regime_1m_bars_.size();
            const Candle& c1 = post_regime_1m_bars_[n - 3];
            const Candle& c2 = post_regime_1m_bars_[n - 2];
            const Candle& c3 = post_regime_1m_bars_[n - 1];

            if (!config_.require_fvg_after_breakout || c1.timestamp >= regime_confirmed_ts_) {
                FairValueGap created;
                if (fvg_tracker_.detectAndRegister(c1, c2, c3, target_dir, active_regime_, created)) {
                    out.created_fvgs.push_back(created);
                }
            }
        }
    }

    // Step 2: Internal 15m bar aggregation & breakout evaluation at exact 15m completion
    if (auto_aggregate_15m_) {
        int bucket = (mod - session_start_min_) / config_.opening_range_minutes;
        int bucket_end_min = session_start_min_ + (bucket + 1) * config_.opening_range_minutes;

        // If we jumped into a new bucket without seeing the exact closing minute of the previous bucket,
        // flush the previous bucket BEFORE evaluating the new bucket.
        if (has_agg_15m_ && bucket != agg_15m_bucket_) {
            evaluate15mBar(agg_15m_, out);
            has_agg_15m_ = false;
        }

        if (!has_agg_15m_) {
            DateTimeIST dt = TimeUtils::epochToIst(candle_1m.timestamp);
            int b_start_min = session_start_min_ + bucket * config_.opening_range_minutes;
            dt.hour = b_start_min / 60;
            dt.minute = b_start_min % 60;
            dt.second = 0;

            agg_15m_.timestamp = TimeUtils::istToEpoch(dt);
            agg_15m_.open = candle_1m.open;
            agg_15m_.high = candle_1m.high;
            agg_15m_.low = candle_1m.low;
            agg_15m_.close = candle_1m.close;
            agg_15m_.volume = candle_1m.volume;
            agg_15m_.timeframe = Timeframe::M15;
            agg_15m_bucket_ = bucket;
            has_agg_15m_ = true;
        } else {
            if (candle_1m.high > agg_15m_.high) agg_15m_.high = candle_1m.high;
            if (candle_1m.low < agg_15m_.low) agg_15m_.low = candle_1m.low;
            agg_15m_.close = candle_1m.close;
            agg_15m_.volume += candle_1m.volume;
        }

        int bar_close_min = TimeUtils::istMinutesOfDay(candle_1m.closeTimestamp());
        if (bar_close_min >= bucket_end_min) {
            evaluate15mBar(agg_15m_, out);
            has_agg_15m_ = false;
        }
    }

    return out;
}

void OrbFvgStrategy::notifyTradeClosed(SetupRegime trade_regime,
                                       bool exited_via_stop_loss,
                                       double net_pnl,
                                       int64_t exit_timestamp) {
    if (!config_.enable_failed_breakout) return;

    bool failed = false;
    if (config_.failure_condition == BreakoutFailureCondition::STOP_LOSS_EXECUTED) {
        failed = exited_via_stop_loss;
    } else {
        failed = exited_via_stop_loss || (net_pnl < 0.0);
    }

    if (!failed) return;

    if (trade_regime == SetupRegime::BULLISH_BREAKOUT &&
        bullish_failure_state_ == FailureState::INACTIVE) {
        bullish_failure_state_ = FailureState::ARMED;
        bullish_failure_armed_ts_ = exit_timestamp;
    } else if (trade_regime == SetupRegime::BEARISH_BREAKOUT &&
               bearish_failure_state_ == FailureState::INACTIVE) {
        bearish_failure_state_ = FailureState::ARMED;
        bearish_failure_armed_ts_ = exit_timestamp;
    }
}

void OrbFvgStrategy::notifyEntryExecuted(int fvg_id) {
    fvg_tracker_.recordEntryExecuted(fvg_id);
}

void OrbFvgStrategy::notifyTradeOutcome(int fvg_id, bool is_winner) {
    fvg_tracker_.recordTradeOutcome(fvg_id, is_winner);
}

} // namespace trading
