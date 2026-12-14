#include "TestFramework.h"
#include "MarketData.h"
#include "TimeUtils.h"

#include <cstdio>
#include <fstream>

using namespace trading;

TEST_CASE(market_data_missing_and_duplicate_handling) {
    const std::string tmp_path = "build/test_market_data_tmp.csv";
    TimeUtils::ensureDirectory("build");
    {
        std::ofstream ofs(tmp_path.c_str(), std::ios::out | std::ios::trunc);
        ofs << "# SYNTHETIC TEST DATA\n";
        ofs << "timestamp,open,high,low,close,volume\n";
        // Out of order + duplicate + 2-minute missing gap (09:16, 09:17 missing) + invalid OHLC row
        ofs << "2025-01-15 09:18:00,102,104,101,103,100\n";
        ofs << "2025-01-15 09:15:00,100,102,99,101,100\n";
        ofs << "2025-01-15 09:15:00,100,105,98,101,200\n"; // Duplicate
        ofs << "2025-01-15 09:19:00,103,100,104,102,100\n"; // Invalid: high < low
    }

    std::vector<Candle> candles;
    DataLoadReport rep;
    std::string err;
    bool ok = MarketDataLoader::loadCandlesFromCsv(
        tmp_path, Timeframe::M1, TimestampConvention::BAR_OPEN,
        DuplicateTimestampPolicy::KEEP_FIRST, 330, 555, 930, candles, rep, err);

    std::remove(tmp_path.c_str());

    ASSERT_TRUE(ok);
    ASSERT_TRUE(rep.marked_synthetic);
    ASSERT_EQ(rep.valid_candles, static_cast<size_t>(2)); // 09:15 and 09:18
    ASSERT_EQ(rep.duplicate_timestamps, static_cast<size_t>(1));
    ASSERT_EQ(rep.invalid_rows, static_cast<size_t>(1));
    ASSERT_EQ(rep.missing_candles_count, static_cast<size_t>(2)); // 09:16, 09:17
    // Chronologically sorted and KEEP_FIRST preserved high=102 for 09:15
    ASSERT_TRUE(candles[0].timestamp < candles[1].timestamp);
    ASSERT_NEAR(candles[0].high, 102.0, 1e-9);
}

TEST_CASE(market_data_timezone_utc_to_ist_and_aggregation) {
    int64_t ep_ist = 0, ep_utc = 0;
    // 09:15:00 IST == 03:45:00 UTC
    ASSERT_TRUE(TimeUtils::parseTimestampToEpoch("2025-01-15 09:15:00", ep_ist, 330));
    ASSERT_TRUE(TimeUtils::parseTimestampToEpoch("2025-01-15T03:45:00Z", ep_utc, 330));
    ASSERT_EQ(ep_ist, ep_utc);
    ASSERT_EQ(TimeUtils::istMinutesOfDay(ep_utc), 555);

    std::vector<Candle> bars1m;
    for (int i = 0; i < 15; ++i) {
        Candle c;
        c.timestamp = ep_ist + i * 60LL;
        c.open = 100.0 + i;
        c.high = 105.0 + i;
        c.low = 99.0 + i;
        c.close = 101.0 + i;
        c.volume = 10.0;
        c.timeframe = Timeframe::M1;
        bars1m.push_back(c);
    }

    std::vector<Candle> bars15m = MarketDataLoader::aggregate1mTo15m(bars1m, 555, 930, 15);
    ASSERT_EQ(bars15m.size(), static_cast<size_t>(1));
    ASSERT_NEAR(bars15m[0].open, 100.0, 1e-9);
    ASSERT_NEAR(bars15m[0].high, 119.0, 1e-9);
    ASSERT_NEAR(bars15m[0].low, 99.0, 1e-9);
    ASSERT_NEAR(bars15m[0].close, 115.0, 1e-9);
    ASSERT_NEAR(bars15m[0].volume, 150.0, 1e-9);
}
