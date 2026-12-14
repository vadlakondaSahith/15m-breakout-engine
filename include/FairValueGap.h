#ifndef TRADING_FAIR_VALUE_GAP_H
#define TRADING_FAIR_VALUE_GAP_H

#include "Candle.h"
#include <cstdint>
#include <string>
#include <vector>

namespace trading {

enum class FvgDirection {
    BULLISH = 1,
    BEARISH = -1
};

inline std::string fvgDirectionToString(FvgDirection d) {
    return d == FvgDirection::BULLISH ? "BULLISH" : "BEARISH";
}

enum class SetupRegime {
    NONE = 0,
    BULLISH_BREAKOUT = 1,
    BEARISH_BREAKOUT = 2,
    BULLISH_FAILED_BREAKOUT = 3,
    BEARISH_FAILED_BREAKOUT = 4
};

inline std::string setupRegimeToString(SetupRegime r) {
    switch (r) {
        case SetupRegime::BULLISH_BREAKOUT:        return "BULLISH_BREAKOUT";
        case SetupRegime::BEARISH_BREAKOUT:        return "BEARISH_BREAKOUT";
        case SetupRegime::BULLISH_FAILED_BREAKOUT: return "BULLISH_FAILED_BREAKOUT";
        case SetupRegime::BEARISH_FAILED_BREAKOUT: return "BEARISH_FAILED_BREAKOUT";
        default:                                   return "NONE";
    }
}

struct FairValueGap {
    int id = 0;
    FvgDirection direction = FvgDirection::BULLISH;
    SetupRegime regime = SetupRegime::NONE;

    int64_t creation_timestamp = 0; // c3 close timestamp
    int64_t c1_timestamp = 0;
    int64_t c2_timestamp = 0;
    int64_t c3_timestamp = 0;

    double upper_boundary = 0.0;
    double lower_boundary = 0.0;
    double creation_price = 0.0; // c3.close

    bool mitigated = false;
    int64_t first_retest_timestamp = 0;

    int successful_entries = 0;   // Executed/successful entries taken from this FVG (max 2)
    int winning_entries = 0;      // Winning trades from this FVG
    bool eligible_for_reentry = true;

    // Retest -> confirmation state
    bool awaiting_confirmation = false;
    int64_t retest_candle_open_ts = 0;
    int64_t retest_candle_close_ts = 0;

    double sizePoints() const { return upper_boundary - lower_boundary; }
    bool containsClose(double price) const {
        return price >= lower_boundary && price <= upper_boundary;
    }
    bool candleTouchedZone(const Candle& c) const {
        return c.low <= upper_boundary && c.high >= lower_boundary;
    }
};

struct FvgConfirmationEvent {
    int fvg_id = 0;
    FvgDirection direction = FvgDirection::BULLISH;
    SetupRegime regime = SetupRegime::NONE;
    double fvg_lower = 0.0;
    double fvg_upper = 0.0;
    int64_t retest_timestamp = 0;
    int64_t confirmation_timestamp = 0; // Close time of confirmation candle
    double confirmation_close_price = 0.0;
    int entry_sequence_on_fvg = 1; // 1 = first entry, 2 = second entry
    bool was_previously_mitigated = false;
};

class FvgTracker {
public:
    FvgTracker(double min_fvg_points = 0.01,
               int max_entries_per_fvg = 2,
               bool count_only_winning_entries = false);

    void reset();

    // Invalidates existing FVGs of a different regime (e.g. when regime flips).
    void invalidateByRegime(SetupRegime regime_to_invalidate);

    // Evaluates 3-candle FVG creation at c3 close. Only checks after c3 is complete.
    bool detectAndRegister(const Candle& c1,
                           const Candle& c2,
                           const Candle& c3,
                           FvgDirection target_direction,
                           SetupRegime regime,
                           FairValueGap& out_created);

    // Evaluates retests and confirmations on existing eligible FVGs for the given active regime.
    std::vector<FvgConfirmationEvent> processBarForConfirmations(const Candle& bar,
                                                                 SetupRegime active_regime,
                                                                 FvgDirection active_direction);

    // Marks an entry taken on the given FVG ID. Updates eligibility against max_entries_per_fvg.
    void recordEntryExecuted(int fvg_id);
    void recordTradeOutcome(int fvg_id, bool is_winner);

    const std::vector<FairValueGap>& fvgs() const { return fvgs_; }
    FairValueGap* findById(int id);
    const FairValueGap* findById(int id) const;

private:
    double min_fvg_points_;
    int max_entries_per_fvg_;
    bool count_only_winning_entries_;
    int next_id_;
    std::vector<FairValueGap> fvgs_;

    void refreshEligibility(FairValueGap& fvg);
};

} // namespace trading

#endif // TRADING_FAIR_VALUE_GAP_H
