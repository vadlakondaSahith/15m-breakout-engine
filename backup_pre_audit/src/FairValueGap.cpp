#include "FairValueGap.h"

namespace trading {

FvgTracker::FvgTracker(double min_fvg_points,
                       int max_entries_per_fvg,
                       bool count_only_winning_entries)
    : min_fvg_points_(min_fvg_points),
      max_entries_per_fvg_(max_entries_per_fvg),
      count_only_winning_entries_(count_only_winning_entries),
      next_id_(1) {}

void FvgTracker::reset() {
    fvgs_.clear();
    next_id_ = 1;
}

void FvgTracker::invalidateByRegime(SetupRegime regime_to_invalidate) {
    for (size_t i = 0; i < fvgs_.size(); ++i) {
        if (fvgs_[i].regime == regime_to_invalidate) {
            fvgs_[i].eligible_for_reentry = false;
            fvgs_[i].awaiting_confirmation = false;
        }
    }
}

bool FvgTracker::detectAndRegister(const Candle& c1,
                                   const Candle& c2,
                                   const Candle& c3,
                                   FvgDirection target_direction,
                                   SetupRegime regime,
                                   FairValueGap& out_created) {
    // Require strictly chronological consecutive 1-minute candles
    if (c2.timestamp <= c1.timestamp || c3.timestamp <= c2.timestamp) {
        return false;
    }

    double lower = 0.0;
    double upper = 0.0;

    if (target_direction == FvgDirection::BULLISH) {
        // Bullish FVG: candle 1 high < candle 3 low
        if (c1.high >= c3.low) return false;
        lower = c1.high;
        upper = c3.low;
    } else {
        // Bearish FVG: candle 1 low > candle 3 high
        if (c1.low <= c3.high) return false;
        lower = c3.high;
        upper = c1.low;
    }

    if ((upper - lower) < min_fvg_points_) {
        return false;
    }

    FairValueGap fvg;
    fvg.id = next_id_++;
    fvg.direction = target_direction;
    fvg.regime = regime;
    fvg.c1_timestamp = c1.timestamp;
    fvg.c2_timestamp = c2.timestamp;
    fvg.c3_timestamp = c3.timestamp;
    fvg.creation_timestamp = c3.closeTimestamp();
    fvg.upper_boundary = upper;
    fvg.lower_boundary = lower;
    fvg.creation_price = c3.close;
    fvg.mitigated = false;
    fvg.first_retest_timestamp = 0;
    fvg.successful_entries = 0;
    fvg.winning_entries = 0;
    fvg.eligible_for_reentry = true;
    fvg.awaiting_confirmation = false;

    fvgs_.push_back(fvg);
    out_created = fvg;
    return true;
}

std::vector<FvgConfirmationEvent> FvgTracker::processBarForConfirmations(
    const Candle& bar,
    SetupRegime active_regime,
    FvgDirection active_direction) {
    std::vector<FvgConfirmationEvent> events;
    const int64_t bar_tf_sec = static_cast<int64_t>(bar.timeframe) * 60LL;

    for (size_t i = 0; i < fvgs_.size(); ++i) {
        FairValueGap& fvg = fvgs_[i];
        if (!fvg.eligible_for_reentry) continue;
        if (fvg.regime != active_regime || fvg.direction != active_direction) continue;

        // FVG cannot be retested on or before its c3 creation candle
        if (bar.timestamp <= fvg.c3_timestamp) continue;

        bool confirmed_on_this_bar = false;

        // Step 1: Check confirmation if previous immediately adjacent candle closed inside FVG
        if (fvg.awaiting_confirmation) {
            bool is_immediately_next = (bar.timestamp == fvg.retest_candle_open_ts + bar_tf_sec);
            bool dir_match = (fvg.direction == FvgDirection::BULLISH) ? bar.isBullish() : bar.isBearish();

            if (is_immediately_next && dir_match) {
                FvgConfirmationEvent evt;
                evt.fvg_id = fvg.id;
                evt.direction = fvg.direction;
                evt.regime = fvg.regime;
                evt.fvg_lower = fvg.lower_boundary;
                evt.fvg_upper = fvg.upper_boundary;
                evt.retest_timestamp = fvg.retest_candle_close_ts;
                evt.confirmation_timestamp = bar.closeTimestamp();
                evt.confirmation_close_price = bar.close;
                evt.entry_sequence_on_fvg = fvg.successful_entries + 1;
                evt.was_previously_mitigated = fvg.mitigated;
                events.push_back(evt);

                confirmed_on_this_bar = true;
            }
            fvg.awaiting_confirmation = false;
        }

        // Track mitigation whenever price enters the FVG zone
        bool touched = fvg.candleTouchedZone(bar);
        if (touched) {
            fvg.mitigated = true;
        }

        // Step 2: If not confirmed on this bar, check if this bar itself closes inside FVG as retest
        if (!confirmed_on_this_bar && fvg.containsClose(bar.close)) {
            fvg.awaiting_confirmation = true;
            fvg.retest_candle_open_ts = bar.timestamp;
            fvg.retest_candle_close_ts = bar.closeTimestamp();
            if (fvg.first_retest_timestamp == 0) {
                fvg.first_retest_timestamp = bar.closeTimestamp();
            }
        }
    }

    return events;
}

void FvgTracker::refreshEligibility(FairValueGap& fvg) {
    int count = count_only_winning_entries_ ? fvg.winning_entries : fvg.successful_entries;
    fvg.eligible_for_reentry = (count < max_entries_per_fvg_);
}

void FvgTracker::recordEntryExecuted(int fvg_id) {
    FairValueGap* fvg = findById(fvg_id);
    if (!fvg) return;
    ++fvg->successful_entries;
    fvg->awaiting_confirmation = false;
    refreshEligibility(*fvg);
}

void FvgTracker::recordTradeOutcome(int fvg_id, bool is_winner) {
    FairValueGap* fvg = findById(fvg_id);
    if (!fvg) return;
    if (is_winner) {
        ++fvg->winning_entries;
    }
    refreshEligibility(*fvg);
}

FairValueGap* FvgTracker::findById(int id) {
    for (size_t i = 0; i < fvgs_.size(); ++i) {
        if (fvgs_[i].id == id) return &fvgs_[i];
    }
    return nullptr;
}

const FairValueGap* FvgTracker::findById(int id) const {
    for (size_t i = 0; i < fvgs_.size(); ++i) {
        if (fvgs_[i].id == id) return &fvgs_[i];
    }
    return nullptr;
}

} // namespace trading
