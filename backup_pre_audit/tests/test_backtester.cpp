#include "TestFramework.h"
#include "Analytics.h"
#include "Backtester.h"
#include "TimeUtils.h"

using namespace trading;

namespace {
Candle make1mBar(const std::string& day, int min_of_day, double o, double h, double l, double c) {
    Candle bar;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s %02d:%02d:00", day.c_str(), min_of_day / 60, min_of_day % 60);
    TimeUtils::parseTimestampToEpoch(buf, bar.timestamp, 330);
    bar.open = o;
    bar.high = h;
    bar.low = l;
    bar.close = c;
    bar.volume = 1000.0;
    bar.timeframe = Timeframe::M1;
    return bar;
}

OptionCandle makeOptBar(const std::string& day, int min_of_day, const std::string& sym,
                        double strike, OptionType type, double o, double h, double l, double c) {
    OptionCandle oc;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s %02d:%02d:00", day.c_str(), min_of_day / 60, min_of_day % 60);
    TimeUtils::parseTimestampToEpoch(buf, oc.timestamp, 330);
    oc.symbol = sym;
    oc.underlying = "NIFTY";
    oc.expiry = "2025-01-16";
    oc.strike = strike;
    oc.option_type = type;
    oc.open = o;
    oc.high = h;
    oc.low = l;
    oc.close = c;
    oc.volume = 500.0;
    oc.open_interest = 10000.0;
    return oc;
}

MarketDataSet buildControlledBreakoutDataset(bool include_options, bool hit_sl_and_tp_same_bar) {
    MarketDataSet ds;
    ds.instrument.id = InstrumentId::NIFTY;
    ds.instrument.symbol = "NIFTY";
    ds.instrument.lot_size = 75;
    ds.instrument.strike_step = 50;
    ds.instrument.charges.slippage_points = 0.0; // exact test pricing
    ds.instrument.charges.brokerage_per_order = 20.0;
    ds.has_options_data = include_options;
    ds.is_synthetic = true;

    // Day 1: PDH = 23750, PDL = 23400
    ds.candles_1m.push_back(make1mBar("2025-01-14", 555, 23500, 23750, 23400, 23550));
    ds.candles_1m.push_back(make1mBar("2025-01-14", 929, 23550, 23560, 23540, 23555));

    // Day 2: OR 09:15..09:29 -> [23540, 23580]
    for (int m = 555; m < 570; ++m) {
        ds.candles_1m.push_back(make1mBar("2025-01-15", m, 23560, 23580, 23540, 23565));
    }
    // 09:30..09:44 -> 15m closes 23605 (> ORH 23580)
    for (int m = 570; m < 584; ++m) {
        ds.candles_1m.push_back(make1mBar("2025-01-15", m, 23570, 23595, 23568, 23590));
    }
    ds.candles_1m.push_back(make1mBar("2025-01-15", 584, 23595, 23608, 23594, 23605));

    // 09:45..09:47 -> Bullish FVG [23608, 23618]
    ds.candles_1m.push_back(make1mBar("2025-01-15", 585, 23605, 23608, 23604, 23607));
    ds.candles_1m.push_back(make1mBar("2025-01-15", 586, 23607, 23622, 23606, 23620));
    ds.candles_1m.push_back(make1mBar("2025-01-15", 587, 23620, 23625, 23618, 23623));
    // 09:48 retest inside FVG, 09:49 green confirmation at 23620
    ds.candles_1m.push_back(make1mBar("2025-01-15", 588, 23623, 23624, 23610, 23612));
    ds.candles_1m.push_back(make1mBar("2025-01-15", 589, 23612, 23622, 23611, 23620));

    // Post-entry bars
    if (hit_sl_and_tp_same_bar) {
        // 09:50 hits BOTH option SL (<= 92.5) and option target (>= 112.5) in same bar!
        ds.candles_1m.push_back(make1mBar("2025-01-15", 590, 23620, 23650, 23610, 23630));
    } else {
        ds.candles_1m.push_back(make1mBar("2025-01-15", 590, 23620, 23660, 23619, 23655));
        ds.candles_1m.push_back(make1mBar("2025-01-15", 591, 23655, 23760, 23650, 23755));
    }

    if (include_options) {
        const std::string sym = "NIFTY_2025-01-16_23600_CE";
        ds.option_candles.push_back(makeOptBar("2025-01-15", 589, sym, 23600, OptionType::CE, 98, 102, 97, 100));
        if (hit_sl_and_tp_same_bar) {
            ds.option_candles.push_back(makeOptBar("2025-01-15", 590, sym, 23600, OptionType::CE, 100, 120, 90, 115));
        } else {
            ds.option_candles.push_back(makeOptBar("2025-01-15", 590, sym, 23600, OptionType::CE, 100, 115, 99, 114));
            ds.option_candles.push_back(makeOptBar("2025-01-15", 591, sym, 23600, OptionType::CE, 114, 130, 113, 128));
        }
    }
    return ds;
}

} // namespace

TEST_CASE(backtester_conservative_intrabar_sl_and_target_handling) {
    StrategyConfig cfg;
    cfg.option_sl_points = 7.5;
    cfg.option_target_points = 12.5;
    cfg.conservative_intrabar_execution = true;
    cfg.target_policy = TargetPolicy::OPTION_PREMIUM_PRIORITY;

    // Case 1: Both SL and TP hit in same candle -> conservative assumption must pick SL!
    MarketDataSet ds_ambig = buildControlledBreakoutDataset(true, true);
    Backtester bt(cfg);
    BacktestResult res_ambig = bt.run(ds_ambig);
    ASSERT_EQ(res_ambig.trades.size(), static_cast<size_t>(1));
    ASSERT_EQ(res_ambig.trades[0].execution_mode, ExecutionMode::OPTIONS_PREMIUM);
    ASSERT_EQ(res_ambig.trades[0].exit_reason, ExitReason::OPTION_SL);
    ASSERT_TRUE(res_ambig.trades[0].conservative_intrabar_sl_assumed);
    ASSERT_NEAR(res_ambig.trades[0].exit_option_premium, 92.5, 1e-9);

    // Case 2: Clean target hit + target conflict reporting (option target hit before index PDH=23750)
    MarketDataSet ds_tp = buildControlledBreakoutDataset(true, false);
    BacktestResult res_tp = bt.run(ds_tp);
    ASSERT_EQ(res_tp.trades.size(), static_cast<size_t>(1));
    ASSERT_EQ(res_tp.trades[0].exit_reason, ExitReason::OPTION_TARGET);
    ASSERT_TRUE(res_tp.trades[0].target_conflict_detected);
    ASSERT_NEAR(res_tp.trades[0].option_points_pnl, 12.5, 1e-9);
    ASSERT_TRUE(res_tp.trades[0].net_pnl_inr > 0.0);
}

TEST_CASE(backtester_signal_only_fallback_when_options_unavailable) {
    StrategyConfig cfg;
    MarketDataSet ds_sig_only = buildControlledBreakoutDataset(false, false);

    Backtester bt(cfg);
    BacktestResult res = bt.run(ds_sig_only);
    ASSERT_EQ(res.trades.size(), static_cast<size_t>(1));
    ASSERT_EQ(res.trades[0].execution_mode, ExecutionMode::SIGNAL_ONLY_INDEX);
    ASSERT_EQ(res.trades[0].exit_reason, ExitReason::INDEX_STRUCTURAL_TARGET); // Hit PDH=23750
    ASSERT_NEAR(res.trades[0].entry_option_premium, 0.0, 1e-9); // Never fabricated!
    ASSERT_NEAR(res.trades[0].net_pnl_inr, 0.0, 1e-9);
    ASSERT_NEAR(res.trades[0].index_points_pnl, 130.0, 1e-9); // 23750 - 23620
}

TEST_CASE(backtester_index_structural_sl_and_config_validation) {
    StrategyConfig cfg;
    InstrumentConfig nifty;
    std::string err;
    ASSERT_TRUE(ConfigLoader::loadStrategyConfig("config/strategy_config.json", cfg, err));
    ASSERT_TRUE(ConfigLoader::loadInstrumentConfig("config/nifty_config.json", nifty, err));
    ValidationResult v = ConfigLoader::validate(cfg, &nifty);
    ASSERT_TRUE(v.valid);

    // Signal-only dataset where 09:50 drops below FVG lower (23608) -> triggers INDEX_STRUCTURAL_SL
    MarketDataSet ds = buildControlledBreakoutDataset(false, false);
    ds.candles_1m[ds.candles_1m.size() - 2] = make1mBar("2025-01-15", 590, 23620, 23621, 23600, 23602);
    ds.candles_1m.pop_back();

    Backtester bt(cfg);
    BacktestResult res = bt.run(ds);
    ASSERT_EQ(res.trades.size(), static_cast<size_t>(1));
    ASSERT_EQ(res.trades[0].exit_reason, ExitReason::INDEX_STRUCTURAL_SL);
    ASSERT_NEAR(res.trades[0].exit_index_price, 23608.0, 1e-9);
    ASSERT_NEAR(res.trades[0].index_points_pnl, -12.0, 1e-9);
}
