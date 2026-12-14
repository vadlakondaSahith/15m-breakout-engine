#ifndef TRADING_ANALYTICS_H
#define TRADING_ANALYTICS_H

#include "Backtester.h"
#include "Trade.h"
#include <map>
#include <string>
#include <vector>

namespace trading {

struct PerformanceMetrics {
    int total_trades = 0;
    int winning_trades = 0;
    int losing_trades = 0;
    int breakeven_trades = 0;
    double win_rate_pct = 0.0;

    // Monetary (INR) computed strictly over OPTIONS_PREMIUM trades
    double gross_profit_inr = 0.0;
    double gross_loss_inr = 0.0; // Stored as positive magnitude
    double total_charges_inr = 0.0;
    double net_profit_inr = 0.0;
    double profit_factor = 0.0;
    double avg_win = 0.0;
    double avg_loss = 0.0;
    double avg_risk_reward = 0.0;
    double expectancy = 0.0;
    double max_drawdown = 0.0;
    int options_winning_trades = 0;
    int options_losing_trades = 0;
    double options_win_rate_pct = 0.0;

    // Underlying index points (always tracked cleanly across all trades without mixing units)
    double total_index_points = 0.0;
    double gross_index_profit_pts = 0.0;
    double gross_index_loss_pts = 0.0;
    double max_index_drawdown_pts = 0.0;
    double avg_win_index_pts = 0.0;
    double avg_loss_index_pts = 0.0;
    double profit_factor_index = 0.0;
    double expectancy_index_pts = 0.0;

    int max_consecutive_wins = 0;
    int max_consecutive_losses = 0;

    int options_mode_trades = 0;
    int signal_only_trades = 0;
    int target_conflicts = 0;
    int conservative_intrabar_assumptions = 0;
};

struct PeriodPerformance {
    std::string period_key; // YYYY-MM-DD or YYYY-MM
    PerformanceMetrics metrics;
};

struct FullAnalyticsReport {
    bool any_synthetic_data = false;
    bool has_options_pnl = false;
    bool has_signal_only_trades = false;

    PerformanceMetrics overall;
    PerformanceMetrics ce_performance;
    PerformanceMetrics pe_performance;
    PerformanceMetrics nifty_performance;
    PerformanceMetrics sensex_performance;
    PerformanceMetrics breakout_performance;
    PerformanceMetrics failed_breakout_performance;
    PerformanceMetrics first_entry_performance;
    PerformanceMetrics second_entry_performance;

    std::vector<PeriodPerformance> monthly_performance;
    std::vector<PeriodPerformance> daily_performance;
};

class AnalyticsEngine {
public:
    static PerformanceMetrics computeMetrics(const std::vector<TradeRecord>& trades);

    static FullAnalyticsReport analyze(const std::vector<BacktestResult>& results);

    static std::string formatSummaryText(const FullAnalyticsReport& report,
                                         const std::vector<BacktestResult>& results);

    static bool exportReports(const std::string& reports_dir,
                              const std::string& tag,
                              const FullAnalyticsReport& report,
                              const std::vector<BacktestResult>& results,
                              std::string& out_error);
};

} // namespace trading

#endif // TRADING_ANALYTICS_H
