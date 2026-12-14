#include "TestFramework.h"
#include "OpeningRange.h"
#include "TimeUtils.h"

using namespace trading;

namespace {
Candle make1m(const std::string& ts_str, double o, double h, double l, double c) {
    Candle bar;
    TimeUtils::parseTimestampToEpoch(ts_str, bar.timestamp, 330);
    bar.open = o;
    bar.high = h;
    bar.low = l;
    bar.close = c;
    bar.volume = 100.0;
    bar.timeframe = Timeframe::M1;
    return bar;
}
} // namespace

TEST_CASE(opening_range_calculation_and_no_early_establishment) {
    OpeningRangeTracker tracker(555, 15);

    // Feed 09:15..09:28 (first 14 bars) -> must NOT be established yet (no look-ahead)
    for (int m = 15; m <= 28; ++m) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "2025-01-15 09:%02d:00", m);
        double h = (m == 20) ? 23650.0 : 23610.0;
        double l = (m == 22) ? 23540.0 : 23580.0;
        tracker.on1mCandle(make1m(buf, 23600.0, h, l, 23605.0));
        ASSERT_FALSE(tracker.isEstablished());
    }

    // Feed 09:29 (completes at 09:30:00) -> OR becomes established
    tracker.on1mCandle(make1m("2025-01-15 09:29:00", 23605.0, 23620.0, 23590.0, 23612.0));
    ASSERT_TRUE(tracker.isEstablished());

    const OpeningRangeData& d = tracker.data();
    ASSERT_NEAR(d.or_open, 23600.0, 1e-9);
    ASSERT_NEAR(d.orh, 23650.0, 1e-9);
    ASSERT_NEAR(d.orl, 23540.0, 1e-9);
    ASSERT_NEAR(d.or_close, 23612.0, 1e-9);
    ASSERT_EQ(d.bars_collected, 15);
}
