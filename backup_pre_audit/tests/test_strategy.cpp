#include "TestFramework.h"
#include "Strategy.h"
#include "TimeUtils.h"

using namespace trading;

namespace {

StrategyConfig makeDefaultTestConfig() {
    StrategyConfig cfg;
    cfg.min_fvg_points = 0.5;
    cfg.max_entries_per_fvg = 2;
    cfg.enable_failed_breakout = true;
    cfg.failure_condition = BreakoutFailureCondition::STOP_LOSS_EXECUTED;
    return cfg;
}

Candle makeCandle(const std::string& ts_str, double o, double h, double l, double c, Timeframe tf) {
    Candle bar;
    TimeUtils::parseTimestampToEpoch(ts_str, bar.timestamp, 330);
    bar.open = o;
    bar.high = h;
    bar.low = l;
    bar.close = c;
    bar.volume = 100.0;
    bar.timeframe = tf;
    return bar;
}

void feedOpeningRange15m(OrbFvgStrategy& strat, const std::string& day, double orl, double orh) {
    strat.onCompleted15mCandle(makeCandle(day + " 09:15:00", (orl + orh) * 0.5, orh, orl, orh - 5.0, Timeframe::M15));
}

} // namespace

TEST_CASE(strategy_valid_and_wick_only_bullish_breakout) {
    OrbFvgStrategy strat(InstrumentId::NIFTY, makeDefaultTestConfig());
    strat.setAutoAggregate15m(false);
    feedOpeningRange15m(strat, "2025-01-15", 23500.0, 23600.0);
    ASSERT_TRUE(strat.openingRange().established);

    // Wick-only above ORH (high=23620, close=23598 <= 23600) -> INVALID breakout
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:30:00", 23590, 23620, 23585, 23598, Timeframe::M15));
    ASSERT_EQ(strat.bullishBreakoutState(), BreakoutState::INACTIVE);
    ASSERT_EQ(strat.activeRegime(), SetupRegime::NONE);

    // Completed 15m close strictly above ORH (close=23610 > 23600) -> VALID bullish breakout
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:45:00", 23598, 23615, 23595, 23610, Timeframe::M15));
    ASSERT_EQ(strat.bullishBreakoutState(), BreakoutState::CONFIRMED);
    ASSERT_EQ(strat.activeRegime(), SetupRegime::BULLISH_BREAKOUT);
}

TEST_CASE(strategy_valid_and_wick_only_bearish_breakout) {
    OrbFvgStrategy strat(InstrumentId::SENSEX, makeDefaultTestConfig());
    strat.setAutoAggregate15m(false);
    feedOpeningRange15m(strat, "2025-01-15", 77500.0, 77700.0);

    // Wick-only below ORL (low=77450, close=77510 >= 77500) -> INVALID
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:30:00", 77530, 77540, 77450, 77510, Timeframe::M15));
    ASSERT_EQ(strat.bearishBreakoutState(), BreakoutState::INACTIVE);

    // Close strictly below ORL (close=77480 < 77500) -> VALID
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:45:00", 77510, 77515, 77470, 77480, Timeframe::M15));
    ASSERT_EQ(strat.bearishBreakoutState(), BreakoutState::CONFIRMED);
    ASSERT_EQ(strat.activeRegime(), SetupRegime::BEARISH_BREAKOUT);
}

TEST_CASE(strategy_bullish_failed_breakout_confirmation) {
    OrbFvgStrategy strat(InstrumentId::NIFTY, makeDefaultTestConfig());
    strat.setAutoAggregate15m(false);
    feedOpeningRange15m(strat, "2025-01-15", 23500.0, 23600.0);

    // Bullish breakout confirmed at 09:45 close (10:00:00? here 09:30->09:45:00)
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:30:00", 23590, 23615, 23585, 23612, Timeframe::M15));
    ASSERT_EQ(strat.bullishBreakoutState(), BreakoutState::CONFIRMED);

    // If 15m closes below ORH WITHOUT an actual failed trade -> must NOT trigger failed breakout
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:45:00", 23612, 23614, 23580, 23590, Timeframe::M15));
    ASSERT_EQ(strat.bullishFailureState(), FailureState::INACTIVE);

    // Simulate actual trade SL exit at 10:02:00
    int64_t sl_ts = 0;
    TimeUtils::parseTimestampToEpoch("2025-01-15 10:02:00", sl_ts, 330);
    strat.notifyTradeClosed(SetupRegime::BULLISH_BREAKOUT, true, -750.0, sl_ts);
    ASSERT_EQ(strat.bullishFailureState(), FailureState::ARMED);

    // Completed 15m bar (10:00..10:15) closes back below ORH (23585 < 23600) -> Bullish failure confirmed!
    strat.onCompleted15mCandle(makeCandle("2025-01-15 10:00:00", 23605, 23608, 23580, 23585, Timeframe::M15));
    ASSERT_EQ(strat.bullishFailureState(), FailureState::CONFIRMED);
    ASSERT_EQ(strat.bullishBreakoutState(), BreakoutState::SUPERSEDED_BY_FAILURE);
    ASSERT_EQ(strat.activeRegime(), SetupRegime::BULLISH_FAILED_BREAKOUT);

    // Now monitor bearish 1m FVG -> retest -> red confirmation -> PE signal!
    strat.on1mCandle(makeCandle("2025-01-15 10:15:00", 23585, 23586, 23580, 23581, Timeframe::M1)); // c1 low=23580
    strat.on1mCandle(makeCandle("2025-01-15 10:16:00", 23581, 23582, 23565, 23567, Timeframe::M1)); // c2
    auto out_c3 = strat.on1mCandle(makeCandle("2025-01-15 10:17:00", 23567, 23570, 23562, 23564, Timeframe::M1)); // c3 high=23570 -> FVG [23570, 23580]
    ASSERT_EQ(out_c3.created_fvgs.size(), static_cast<size_t>(1));

    strat.on1mCandle(makeCandle("2025-01-15 10:18:00", 23564, 23578, 23563, 23575, Timeframe::M1)); // retest closes inside
    auto out_sig = strat.on1mCandle(makeCandle("2025-01-15 10:19:00", 23575, 23576, 23565, 23566, Timeframe::M1)); // red confirmation
    ASSERT_EQ(out_sig.signals.size(), static_cast<size_t>(1));
    ASSERT_EQ(out_sig.signals[0].option_type, OptionType::PE);
    ASSERT_EQ(out_sig.signals[0].regime, SetupRegime::BULLISH_FAILED_BREAKOUT);
}

TEST_CASE(strategy_bearish_failed_breakout_confirmation) {
    OrbFvgStrategy strat(InstrumentId::NIFTY, makeDefaultTestConfig());
    strat.setAutoAggregate15m(false);
    feedOpeningRange15m(strat, "2025-01-15", 23500.0, 23600.0);

    // Bearish breakout
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:30:00", 23510, 23515, 23480, 23485, Timeframe::M15));
    ASSERT_EQ(strat.bearishBreakoutState(), BreakoutState::CONFIRMED);

    int64_t sl_ts = 0;
    TimeUtils::parseTimestampToEpoch("2025-01-15 09:50:00", sl_ts, 330);
    strat.notifyTradeClosed(SetupRegime::BEARISH_BREAKOUT, true, -600.0, sl_ts);
    ASSERT_EQ(strat.bearishFailureState(), FailureState::ARMED);

    // Completed 15m bar closes back ABOVE ORL (23515 > 23500) -> Bearish failure confirmed -> CE setup!
    strat.onCompleted15mCandle(makeCandle("2025-01-15 09:45:00", 23485, 23520, 23482, 23515, Timeframe::M15));
    ASSERT_EQ(strat.bearishFailureState(), FailureState::CONFIRMED);
    ASSERT_EQ(strat.bearishBreakoutState(), BreakoutState::SUPERSEDED_BY_FAILURE);
    ASSERT_EQ(strat.activeRegime(), SetupRegime::BEARISH_FAILED_BREAKOUT);
}

TEST_CASE(strategy_no_lookahead_15m_breakout_and_prev_session_target_rejection) {
    OrbFvgStrategy strat(InstrumentId::NIFTY, makeDefaultTestConfig());

    // Day 1: establishes PDH = 23620, PDL = 23400
    strat.on1mCandle(makeCandle("2025-01-14 09:15:00", 23500, 23620, 23400, 23550, Timeframe::M1));
    strat.on1mCandle(makeCandle("2025-01-14 15:29:00", 23550, 23560, 23540, 23555, Timeframe::M1));

    // Day 2: OR 23550..23580
    for (int m = 15; m < 30; ++m) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "2025-01-15 09:%02d:00", m);
        strat.on1mCandle(makeCandle(buf, 23560, 23580, 23550, 23570, Timeframe::M1));
    }

    // During 09:30..09:43, price rallies above ORH=23580 AND forms a 3-candle impulse,
    // BUT the 15m candle (09:30-09:45) has NOT completed yet! Must NOT trigger breakout or FVG!
    for (int m = 30; m <= 43; ++m) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "2025-01-15 09:%02d:00", m);
        auto out = strat.on1mCandle(makeCandle(buf, 23575 + (m - 30) * 3, 23579 + (m - 30) * 3, 23574 + (m - 30) * 3, 23578 + (m - 30) * 3, Timeframe::M1));
        ASSERT_EQ(strat.activeRegime(), SetupRegime::NONE);
        ASSERT_EQ(out.created_fvgs.size(), static_cast<size_t>(0));
    }

    // At 09:44 close (09:45:00), 15m closes at 23630 (> ORH 23580 AND already > PDH 23620)
    auto out44 = strat.on1mCandle(makeCandle("2025-01-15 09:44:00", 23625, 23635, 23624, 23630, Timeframe::M1));
    ASSERT_TRUE(out44.regime_changed);
    ASSERT_EQ(strat.activeRegime(), SetupRegime::BULLISH_BREAKOUT);

    // Create FVG above 23630 -> entry above PDH (23620) -> MUST be rejected because PDH is already passed!
    strat.on1mCandle(makeCandle("2025-01-15 09:45:00", 23630, 23633, 23629, 23632, Timeframe::M1)); // c1
    strat.on1mCandle(makeCandle("2025-01-15 09:46:00", 23632, 23646, 23631, 23644, Timeframe::M1)); // c2
    strat.on1mCandle(makeCandle("2025-01-15 09:47:00", 23644, 23648, 23640, 23645, Timeframe::M1)); // c3 -> FVG [23633, 23640]
    strat.on1mCandle(makeCandle("2025-01-15 09:48:00", 23645, 23646, 23634, 23636, Timeframe::M1)); // retest inside
    auto out_rej = strat.on1mCandle(makeCandle("2025-01-15 09:49:00", 23636, 23642, 23635, 23641, Timeframe::M1)); // green confirmation
    ASSERT_EQ(out_rej.signals.size(), static_cast<size_t>(0));
    ASSERT_EQ(out_rej.rejections.size(), static_cast<size_t>(1));
    ASSERT_EQ(out_rej.rejections[0].stage, std::string("STRATEGY"));
}
