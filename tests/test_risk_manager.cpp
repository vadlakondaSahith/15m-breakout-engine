#include "TestFramework.h"
#include "RiskManager.h"
#include "TimeUtils.h"

using namespace trading;

TEST_CASE(risk_manager_daily_loss_and_duplicate_trade_prevention) {
    StrategyConfig cfg;
    cfg.max_daily_loss = 1000.0;
    cfg.max_trades_per_day = 4;
    cfg.max_consecutive_losses = 2;
    cfg.prevent_duplicate_entries = true;
    cfg.fixed_lots = 1;
    cfg.max_lots = 5;

    RiskManager risk(cfg);
    risk.onNewSession(20250115);

    TradeSignal sig;
    TimeUtils::parseTimestampToEpoch("2025-01-15 10:00:00", sig.timestamp, 330);
    sig.option_type = OptionType::CE;
    sig.entry_index_price = 23600.0;

    // Duplicate open position -> rejected
    RiskCheckResult dup = risk.evaluateSignal(sig, 75, true, true, 0);
    ASSERT_FALSE(dup.approved);
    ASSERT_FALSE(dup.rejection_reason.empty());

    // Normal approval
    RiskCheckResult ok = risk.evaluateSignal(sig, 75, true, false, 0);
    ASSERT_TRUE(ok.approved);
    ASSERT_EQ(ok.approved_lots, 1);

    // Record loss exceeding max_daily_loss -> next trade rejected
    risk.recordTradeOpened();
    risk.recordTradeClosed(-1050.0, -25.0, true);
    RiskCheckResult blocked = risk.evaluateSignal(sig, 75, true, false, 0);
    ASSERT_FALSE(blocked.approved);
}

TEST_CASE(risk_manager_max_consecutive_losses_and_cutoff_time) {
    StrategyConfig cfg;
    cfg.max_daily_loss = 10000.0;
    cfg.max_consecutive_losses = 2;
    cfg.last_entry_time = "15:00";

    RiskManager risk(cfg);
    risk.onNewSession(20250115);

    TradeSignal late_sig;
    TimeUtils::parseTimestampToEpoch("2025-01-15 15:05:00", late_sig.timestamp, 330);
    RiskCheckResult late_res = risk.evaluateSignal(late_sig, 75, true, false, 0);
    ASSERT_FALSE(late_res.approved);

    TradeSignal sig;
    TimeUtils::parseTimestampToEpoch("2025-01-15 10:15:00", sig.timestamp, 330);
    risk.recordTradeOpened();
    risk.recordTradeClosed(-400.0, -10.0, true);
    risk.recordTradeOpened();
    risk.recordTradeClosed(-400.0, -10.0, true);

    RiskCheckResult consec_res = risk.evaluateSignal(sig, 75, true, false, 0);
    ASSERT_FALSE(consec_res.approved);
}
