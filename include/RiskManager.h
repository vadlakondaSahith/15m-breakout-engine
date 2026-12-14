#ifndef TRADING_RISK_MANAGER_H
#define TRADING_RISK_MANAGER_H

#include "Config.h"
#include "Signal.h"
#include <cstdint>
#include <string>

namespace trading {

struct RiskCheckResult {
    bool approved = false;
    int approved_lots = 0;
    std::string rejection_reason;
};

class RiskManager {
public:
    explicit RiskManager(const StrategyConfig& config);

    void onNewSession(int session_date_key);

    RiskCheckResult evaluateSignal(const TradeSignal& signal,
                                   int lot_size,
                                   bool has_option_premium,
                                   bool has_open_position,
                                   int current_fvg_entries) const;

    void recordTradeOpened();
    void recordTradeClosed(double net_pnl_inr,
                           double index_points_pnl,
                           bool has_option_premium);

    bool shouldForceEodSquareOff(int64_t timestamp) const;

    int tradesToday() const { return trades_today_; }
    int consecutiveLosses() const { return consecutive_losses_; }
    double dailyRealizedPnlInr() const { return daily_realized_pnl_inr_; }
    double dailyRealizedIndexPoints() const { return daily_realized_index_pts_; }

private:
    StrategyConfig config_;
    int session_start_min_;
    int or_end_min_;
    int last_entry_min_;
    int eod_square_off_min_;

    int current_day_key_;
    int trades_today_;
    int consecutive_losses_;
    double daily_realized_pnl_inr_;
    double daily_realized_index_pts_;
};

} // namespace trading

#endif // TRADING_RISK_MANAGER_H
