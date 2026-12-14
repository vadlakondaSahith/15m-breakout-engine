#include "TestFramework.h"
#include "FairValueGap.h"
#include "TimeUtils.h"

using namespace trading;

namespace {
Candle makeBar(int minute_offset, double o, double h, double l, double c) {
    Candle bar;
    int64_t base = 0;
    TimeUtils::parseTimestampToEpoch("2025-01-15 09:45:00", base, 330);
    bar.timestamp = base + minute_offset * 60LL;
    bar.open = o;
    bar.high = h;
    bar.low = l;
    bar.close = c;
    bar.volume = 100.0;
    bar.timeframe = Timeframe::M1;
    return bar;
}
} // namespace

TEST_CASE(fvg_bullish_and_bearish_identification) {
    FvgTracker tracker(0.5, 2, false);

    // Bullish FVG: c1.high=105 < c3.low=112 -> [105, 112]
    Candle c1 = makeBar(0, 100, 105, 99, 104);
    Candle c2 = makeBar(1, 104, 115, 104, 114);
    Candle c3 = makeBar(2, 114, 118, 112, 116);
    FairValueGap bull;
    ASSERT_TRUE(tracker.detectAndRegister(c1, c2, c3, FvgDirection::BULLISH, SetupRegime::BULLISH_BREAKOUT, bull));
    ASSERT_NEAR(bull.lower_boundary, 105.0, 1e-9);
    ASSERT_NEAR(bull.upper_boundary, 112.0, 1e-9);
    ASSERT_EQ(bull.creation_timestamp, c3.closeTimestamp());
    ASSERT_FALSE(bull.mitigated);

    // Bearish FVG: c1.low=210 > c3.high=202 -> [202, 210]
    Candle b1 = makeBar(10, 215, 216, 210, 211);
    Candle b2 = makeBar(11, 211, 212, 198, 200);
    Candle b3 = makeBar(12, 200, 202, 195, 197);
    FairValueGap bear;
    ASSERT_TRUE(tracker.detectAndRegister(b1, b2, b3, FvgDirection::BEARISH, SetupRegime::BEARISH_BREAKOUT, bear));
    ASSERT_NEAR(bear.lower_boundary, 202.0, 1e-9);
    ASSERT_NEAR(bear.upper_boundary, 210.0, 1e-9);
}

TEST_CASE(fvg_retest_close_inside_vs_outside_and_confirmation_candles) {
    FvgTracker tracker(0.5, 2, false);
    Candle c1 = makeBar(0, 100, 105, 99, 104);
    Candle c2 = makeBar(1, 104, 115, 104, 114);
    Candle c3 = makeBar(2, 114, 118, 112, 116);
    FairValueGap bull;
    ASSERT_TRUE(tracker.detectAndRegister(c1, c2, c3, FvgDirection::BULLISH, SetupRegime::BULLISH_BREAKOUT, bull));

    // Bar 3: wicks into FVG [105, 112] (low=108), but closes OUTSIDE (close=113) -> invalid retest!
    Candle wick_outside = makeBar(3, 116, 116, 108, 113);
    auto ev1 = tracker.processBarForConfirmations(wick_outside, SetupRegime::BULLISH_BREAKOUT, FvgDirection::BULLISH);
    ASSERT_EQ(ev1.size(), static_cast<size_t>(0));

    // Next bar is green -> must NOT fire signal because previous bar closed outside FVG
    Candle green_no_retest = makeBar(4, 113, 117, 113, 116);
    auto ev2 = tracker.processBarForConfirmations(green_no_retest, SetupRegime::BULLISH_BREAKOUT, FvgDirection::BULLISH);
    ASSERT_EQ(ev2.size(), static_cast<size_t>(0));

    // Bar 5: closes INSIDE FVG [105, 112] (close=109) -> valid retest, still no entry before confirmation!
    Candle retest_inside = makeBar(5, 115, 115, 107, 109);
    auto ev3 = tracker.processBarForConfirmations(retest_inside, SetupRegime::BULLISH_BREAKOUT, FvgDirection::BULLISH);
    ASSERT_EQ(ev3.size(), static_cast<size_t>(0));

    // Bar 6: RED candle closing outside -> fails bullish confirmation
    Candle red_fail = makeBar(6, 109, 110, 103, 104);
    auto ev4 = tracker.processBarForConfirmations(red_fail, SetupRegime::BULLISH_BREAKOUT, FvgDirection::BULLISH);
    ASSERT_EQ(ev4.size(), static_cast<size_t>(0));

    // Bar 7: closes INSIDE FVG again (close=108)
    Candle retest_inside_2 = makeBar(7, 104, 110, 104, 108);
    tracker.processBarForConfirmations(retest_inside_2, SetupRegime::BULLISH_BREAKOUT, FvgDirection::BULLISH);

    // Bar 8: GREEN confirmation candle -> fires entry #1!
    Candle green_confirm = makeBar(8, 108, 114, 108, 113);
    auto ev5 = tracker.processBarForConfirmations(green_confirm, SetupRegime::BULLISH_BREAKOUT, FvgDirection::BULLISH);
    ASSERT_EQ(ev5.size(), static_cast<size_t>(1));
    ASSERT_NEAR(ev5[0].confirmation_close_price, 113.0, 1e-9);
    ASSERT_EQ(ev5[0].entry_sequence_on_fvg, 1);
}

TEST_CASE(fvg_bearish_red_confirmation_reentry_after_mitigation_and_cap_at_two) {
    FvgTracker tracker(0.5, 2, false);
    Candle b1 = makeBar(0, 215, 216, 210, 211);
    Candle b2 = makeBar(1, 211, 212, 198, 200);
    Candle b3 = makeBar(2, 200, 202, 195, 197);
    FairValueGap bear;
    ASSERT_TRUE(tracker.detectAndRegister(b1, b2, b3, FvgDirection::BEARISH, SetupRegime::BEARISH_BREAKOUT, bear));

    // Entry #1
    Candle r1 = makeBar(3, 197, 208, 197, 206); // closes inside [202, 210]
    tracker.processBarForConfirmations(r1, SetupRegime::BEARISH_BREAKOUT, FvgDirection::BEARISH);
    Candle c_red1 = makeBar(4, 206, 206, 199, 200); // red confirmation
    auto ev1 = tracker.processBarForConfirmations(c_red1, SetupRegime::BEARISH_BREAKOUT, FvgDirection::BEARISH);
    ASSERT_EQ(ev1.size(), static_cast<size_t>(1));
    tracker.recordEntryExecuted(bear.id);
    tracker.recordTradeOutcome(bear.id, true);

    const FairValueGap* f = tracker.findById(bear.id);
    ASSERT_TRUE(f != nullptr);
    ASSERT_TRUE(f->mitigated);
    ASSERT_TRUE(f->eligible_for_reentry);
    ASSERT_EQ(f->successful_entries, 1);

    // Entry #2 (re-entry AFTER mitigation!)
    Candle r2 = makeBar(5, 200, 207, 200, 205); // closes inside [202, 210]
    tracker.processBarForConfirmations(r2, SetupRegime::BEARISH_BREAKOUT, FvgDirection::BEARISH);
    Candle c_red2 = makeBar(6, 205, 205, 198, 199); // red confirmation
    auto ev2 = tracker.processBarForConfirmations(c_red2, SetupRegime::BEARISH_BREAKOUT, FvgDirection::BEARISH);
    ASSERT_EQ(ev2.size(), static_cast<size_t>(1));
    ASSERT_TRUE(ev2[0].was_previously_mitigated);
    ASSERT_EQ(ev2[0].entry_sequence_on_fvg, 2);
    tracker.recordEntryExecuted(bear.id);
    tracker.recordTradeOutcome(bear.id, true);

    ASSERT_FALSE(tracker.findById(bear.id)->eligible_for_reentry);

    // Entry #3 attempt -> MUST BE PREVENTED!
    Candle r3 = makeBar(7, 199, 206, 199, 204);
    tracker.processBarForConfirmations(r3, SetupRegime::BEARISH_BREAKOUT, FvgDirection::BEARISH);
    Candle c_red3 = makeBar(8, 204, 204, 196, 197);
    auto ev3 = tracker.processBarForConfirmations(c_red3, SetupRegime::BEARISH_BREAKOUT, FvgDirection::BEARISH);
    ASSERT_EQ(ev3.size(), static_cast<size_t>(0));
}
