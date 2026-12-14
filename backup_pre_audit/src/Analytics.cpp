#include "Analytics.h"
#include "TimeUtils.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace trading {

namespace {

void appendPeriodSorted(const std::map<std::string, std::vector<TradeRecord> >& grouped,
                        std::vector<PeriodPerformance>& out) {
    out.clear();
    for (std::map<std::string, std::vector<TradeRecord> >::const_iterator it = grouped.begin();
         it != grouped.end(); ++it) {
        PeriodPerformance pp;
        pp.period_key = it->first;
        pp.metrics = AnalyticsEngine::computeMetrics(it->second);
        out.push_back(pp);
    }
}

void writeMetricsBlock(std::ostringstream& oss,
                       const std::string& title,
                       const PerformanceMetrics& m,
                       bool show_inr) {
    oss << "  [" << title << "]\n";
    oss << "    Trades: " << m.total_trades
        << " (Wins: " << m.winning_trades
        << ", Losses: " << m.losing_trades
        << ", Breakeven: " << m.breakeven_trades
        << ", Win Rate: " << std::fixed << std::setprecision(2) << m.win_rate_pct << "%)\n";
    if (show_inr && m.options_mode_trades > 0) {
        oss << "    Options-Backed Trades (" << m.options_mode_trades << " trades, Win Rate: "
            << m.options_win_rate_pct << "%):\n";
        oss << "      Options P&L (INR): Gross Profit=" << m.gross_profit_inr
            << ", Gross Loss=" << m.gross_loss_inr
            << ", Charges=" << m.total_charges_inr
            << ", Net Profit=" << m.net_profit_inr << "\n";
        oss << "      Avg Win=" << m.avg_win
            << " INR, Avg Loss=" << m.avg_loss
            << " INR, Max Drawdown=" << m.max_drawdown << " INR\n";
        oss << "      Profit Factor=" << m.profit_factor
            << ", Avg R:R=" << m.avg_risk_reward
            << ", Expectancy=" << m.expectancy << " INR\n";
    }
    if (m.signal_only_trades > 0 || !show_inr || m.options_mode_trades == 0) {
        oss << "    Underlying Index Points (" << m.total_trades << " trades"
            << (m.signal_only_trades > 0 ? ", Signal-Only Trades=" + std::to_string(m.signal_only_trades) : "")
            << "):\n";
        oss << "      Net=" << m.total_index_points
            << " pts (Gross+=" << m.gross_index_profit_pts
            << ", Gross-=" << m.gross_index_loss_pts
            << ", Max DD=" << m.max_index_drawdown_pts << " pts)\n";
        oss << "      Avg Win=" << m.avg_win_index_pts
            << " pts, Avg Loss=" << m.avg_loss_index_pts
            << " pts, Profit Factor=" << m.profit_factor_index
            << ", Expectancy=" << m.expectancy_index_pts << " pts\n";
    }
    oss << "    Streaks: Max Consec Wins=" << m.max_consecutive_wins
        << ", Max Consec Losses=" << m.max_consecutive_losses << "\n";
}

std::string csvEscape(const std::string& s) {
    if (s.find(',') == std::string::npos && s.find('"') == std::string::npos) {
        return s;
    }
    std::string out = "\"";
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '"') out += "\"\"";
        else out.push_back(s[i]);
    }
    out += "\"";
    return out;
}

} // namespace

PerformanceMetrics AnalyticsEngine::computeMetrics(const std::vector<TradeRecord>& trades) {
    PerformanceMetrics m;
    if (trades.empty()) return m;

    std::vector<TradeRecord> sorted = trades;
    std::sort(sorted.begin(), sorted.end(),
              [](const TradeRecord& a, const TradeRecord& b) {
                  return a.exit_timestamp < b.exit_timestamp;
              });

    m.total_trades = static_cast<int>(sorted.size());

    int cur_win_streak = 0;
    int cur_loss_streak = 0;

    double equity_inr = 0.0;
    double peak_inr = 0.0;
    double equity_idx = 0.0;
    double peak_idx = 0.0;

    int idx_wins = 0;
    int idx_losses = 0;

    for (size_t i = 0; i < sorted.size(); ++i) {
        const TradeRecord& t = sorted[i];
        if (t.target_conflict_detected) ++m.target_conflicts;
        if (t.conservative_intrabar_sl_assumed) ++m.conservative_intrabar_assumptions;

        if (t.execution_mode == ExecutionMode::OPTIONS_PREMIUM) {
            ++m.options_mode_trades;
            if (t.net_pnl_inr > 0.0) {
                ++m.options_winning_trades;
                m.gross_profit_inr += t.net_pnl_inr;
            } else if (t.net_pnl_inr < 0.0) {
                ++m.options_losing_trades;
                m.gross_loss_inr += (-t.net_pnl_inr);
            }
            m.total_charges_inr += t.charges_inr;
            m.net_profit_inr += t.net_pnl_inr;

            equity_inr += t.net_pnl_inr;
            if (equity_inr > peak_inr) peak_inr = equity_inr;
            double dd_inr = peak_inr - equity_inr;
            if (dd_inr > m.max_drawdown) m.max_drawdown = dd_inr;
        } else {
            ++m.signal_only_trades;
        }

        m.total_index_points += t.index_points_pnl;
        if (t.index_points_pnl > 0.0) {
            ++idx_wins;
            m.gross_index_profit_pts += t.index_points_pnl;
        } else if (t.index_points_pnl < 0.0) {
            ++idx_losses;
            m.gross_index_loss_pts += (-t.index_points_pnl);
        }

        equity_idx += t.index_points_pnl;
        if (equity_idx > peak_idx) peak_idx = equity_idx;
        double dd_idx = peak_idx - equity_idx;
        if (dd_idx > m.max_index_drawdown_pts) m.max_index_drawdown_pts = dd_idx;

        double primary = t.primaryPnlMetric();
        if (primary > 0.0) {
            ++m.winning_trades;
            ++cur_win_streak;
            cur_loss_streak = 0;
            if (cur_win_streak > m.max_consecutive_wins) {
                m.max_consecutive_wins = cur_win_streak;
            }
        } else if (primary < 0.0) {
            ++m.losing_trades;
            ++cur_loss_streak;
            cur_win_streak = 0;
            if (cur_loss_streak > m.max_consecutive_losses) {
                m.max_consecutive_losses = cur_loss_streak;
            }
        } else {
            ++m.breakeven_trades;
            cur_win_streak = 0;
            cur_loss_streak = 0;
        }
    }

    m.win_rate_pct = (static_cast<double>(m.winning_trades) / static_cast<double>(m.total_trades)) * 100.0;

    if (m.options_mode_trades > 0) {
        m.options_win_rate_pct =
            (static_cast<double>(m.options_winning_trades) / static_cast<double>(m.options_mode_trades)) * 100.0;
        m.avg_win = m.options_winning_trades > 0
                        ? (m.gross_profit_inr / static_cast<double>(m.options_winning_trades))
                        : 0.0;
        m.avg_loss = m.options_losing_trades > 0
                         ? (m.gross_loss_inr / static_cast<double>(m.options_losing_trades))
                         : 0.0;
        m.avg_risk_reward = (m.avg_loss > 0.0) ? (m.avg_win / m.avg_loss) : 0.0;
        if (m.gross_loss_inr > 0.0) {
            m.profit_factor = m.gross_profit_inr / m.gross_loss_inr;
        } else if (m.gross_profit_inr > 0.0) {
            m.profit_factor = 999.99;
        }
        double owp = static_cast<double>(m.options_winning_trades) / static_cast<double>(m.options_mode_trades);
        double olp = static_cast<double>(m.options_losing_trades) / static_cast<double>(m.options_mode_trades);
        m.expectancy = (owp * m.avg_win) - (olp * m.avg_loss);
    }

    m.avg_win_index_pts = idx_wins > 0 ? (m.gross_index_profit_pts / static_cast<double>(idx_wins)) : 0.0;
    m.avg_loss_index_pts = idx_losses > 0 ? (m.gross_index_loss_pts / static_cast<double>(idx_losses)) : 0.0;
    if (m.gross_index_loss_pts > 0.0) {
        m.profit_factor_index = m.gross_index_profit_pts / m.gross_index_loss_pts;
    } else if (m.gross_index_profit_pts > 0.0) {
        m.profit_factor_index = 999.99;
    }
    double iwp = static_cast<double>(idx_wins) / static_cast<double>(m.total_trades);
    double ilp = static_cast<double>(idx_losses) / static_cast<double>(m.total_trades);
    m.expectancy_index_pts = (iwp * m.avg_win_index_pts) - (ilp * m.avg_loss_index_pts);

    return m;
}

FullAnalyticsReport AnalyticsEngine::analyze(const std::vector<BacktestResult>& results) {
    FullAnalyticsReport report;

    std::vector<TradeRecord> all_trades;
    std::vector<TradeRecord> ce_trades;
    std::vector<TradeRecord> pe_trades;
    std::vector<TradeRecord> nifty_trades;
    std::vector<TradeRecord> sensex_trades;
    std::vector<TradeRecord> bo_trades;
    std::vector<TradeRecord> fbo_trades;
    std::vector<TradeRecord> first_trades;
    std::vector<TradeRecord> second_trades;

    std::map<std::string, std::vector<TradeRecord> > by_month;
    std::map<std::string, std::vector<TradeRecord> > by_day;

    for (size_t r = 0; r < results.size(); ++r) {
        if (results[r].is_synthetic_data) report.any_synthetic_data = true;
        for (size_t i = 0; i < results[r].trades.size(); ++i) {
            const TradeRecord& t = results[r].trades[i];
            all_trades.push_back(t);

            if (t.execution_mode == ExecutionMode::OPTIONS_PREMIUM) report.has_options_pnl = true;
            else report.has_signal_only_trades = true;

            if (t.option_type == OptionType::CE) ce_trades.push_back(t);
            else if (t.option_type == OptionType::PE) pe_trades.push_back(t);

            if (t.instrument == InstrumentId::NIFTY) nifty_trades.push_back(t);
            else if (t.instrument == InstrumentId::SENSEX) sensex_trades.push_back(t);

            if (t.regime == SetupRegime::BULLISH_FAILED_BREAKOUT ||
                t.regime == SetupRegime::BEARISH_FAILED_BREAKOUT) {
                fbo_trades.push_back(t);
            } else {
                bo_trades.push_back(t);
            }

            if (t.entry_sequence_on_fvg == 1) first_trades.push_back(t);
            else if (t.entry_sequence_on_fvg >= 2) second_trades.push_back(t);

            by_month[TimeUtils::formatIstMonth(t.entry_timestamp)].push_back(t);
            by_day[TimeUtils::formatIstDate(t.entry_timestamp)].push_back(t);
        }
    }

    report.overall = computeMetrics(all_trades);
    report.ce_performance = computeMetrics(ce_trades);
    report.pe_performance = computeMetrics(pe_trades);
    report.nifty_performance = computeMetrics(nifty_trades);
    report.sensex_performance = computeMetrics(sensex_trades);
    report.breakout_performance = computeMetrics(bo_trades);
    report.failed_breakout_performance = computeMetrics(fbo_trades);
    report.first_entry_performance = computeMetrics(first_trades);
    report.second_entry_performance = computeMetrics(second_trades);

    appendPeriodSorted(by_month, report.monthly_performance);
    appendPeriodSorted(by_day, report.daily_performance);

    return report;
}

std::string AnalyticsEngine::formatSummaryText(const FullAnalyticsReport& report,
                                               const std::vector<BacktestResult>& results) {
    std::ostringstream oss;
    oss << "====================================================================\n";
    oss << "  NIFTY 50 & SENSEX 15m ORB + 1m FVG BACKTEST PERFORMANCE REPORT\n";
    oss << "====================================================================\n";

    if (report.any_synthetic_data) {
        oss << "\n*** WARNING: SYNTHETIC SAMPLE DATA USED ***\n";
        oss << "These results were generated on synthetic sample market data solely\n";
        oss << "for pipeline verification. They do NOT represent real strategy performance.\n\n";
    }

    if (report.has_signal_only_trades && !report.has_options_pnl) {
        oss << "Execution Mode: SIGNAL-ONLY UNDERLYING INDEX BACKTEST\n";
        oss << "(Historical options OHLC unavailable; no option premiums fabricated.)\n\n";
    } else if (report.has_options_pnl && report.has_signal_only_trades) {
        oss << "Execution Mode: MIXED (Options Premium + Signal-Only Index Trades)\n\n";
    } else if (report.has_options_pnl) {
        oss << "Execution Mode: HISTORICAL OPTIONS PREMIUM BACKTEST (INR)\n\n";
    }

    for (size_t i = 0; i < results.size(); ++i) {
        const BacktestResult& r = results[i];
        oss << "Instrument: " << r.instrument.symbol
            << " | 1m Bars: " << r.bars_1m_processed
            << " | Sessions w/ OR: " << r.session_opening_ranges.size()
            << " | FVGs Detected: " << r.detected_fvgs.size()
            << " | Trades: " << r.trades.size()
            << " | Rejected Signals: " << r.rejected_signals.size() << "\n";
    }
    oss << "\n";

    bool show_inr = report.has_options_pnl;
    writeMetricsBlock(oss, "OVERALL PERFORMANCE", report.overall, show_inr);
    oss << "\n--- Breakdown By Option Type ---\n";
    writeMetricsBlock(oss, "CE (Bullish)", report.ce_performance, show_inr);
    writeMetricsBlock(oss, "PE (Bearish)", report.pe_performance, show_inr);

    oss << "\n--- Breakdown By Instrument ---\n";
    writeMetricsBlock(oss, "NIFTY 50", report.nifty_performance, show_inr);
    writeMetricsBlock(oss, "SENSEX", report.sensex_performance, show_inr);

    oss << "\n--- Breakdown By Setup Type ---\n";
    writeMetricsBlock(oss, "Standard Breakout", report.breakout_performance, show_inr);
    writeMetricsBlock(oss, "Failed Breakout Reversal", report.failed_breakout_performance, show_inr);

    oss << "\n--- Breakdown By FVG Entry Sequence ---\n";
    writeMetricsBlock(oss, "First Entry on FVG", report.first_entry_performance, show_inr);
    writeMetricsBlock(oss, "Second Entry (Re-entry) on FVG", report.second_entry_performance, show_inr);

    oss << "\n--- Simulation Integrity Counters ---\n";
    oss << "  Target Conflicts Reported: " << report.overall.target_conflicts << "\n";
    oss << "  Conservative Intrabar SL Assumptions: " << report.overall.conservative_intrabar_assumptions << "\n";

    if (!report.monthly_performance.empty()) {
        oss << "\n--- Monthly Performance ---\n";
        for (size_t i = 0; i < report.monthly_performance.size(); ++i) {
            const PeriodPerformance& pp = report.monthly_performance[i];
            oss << "  " << pp.period_key
                << " | Trades=" << pp.metrics.total_trades
                << " | Win%=" << std::fixed << std::setprecision(1) << pp.metrics.win_rate_pct
                << " | IndexPts=" << std::setprecision(2) << pp.metrics.total_index_points;
            if (pp.metrics.options_mode_trades > 0) {
                oss << " | NetINR=" << pp.metrics.net_profit_inr;
            }
            oss << "\n";
        }
    }

    if (!report.daily_performance.empty()) {
        oss << "\n--- Daily Performance ---\n";
        for (size_t i = 0; i < report.daily_performance.size(); ++i) {
            const PeriodPerformance& pp = report.daily_performance[i];
            oss << "  " << pp.period_key
                << " | Trades=" << pp.metrics.total_trades
                << " | Win%=" << std::fixed << std::setprecision(1) << pp.metrics.win_rate_pct
                << " | IndexPts=" << std::setprecision(2) << pp.metrics.total_index_points;
            if (pp.metrics.options_mode_trades > 0) {
                oss << " | NetINR=" << pp.metrics.net_profit_inr;
            }
            oss << "\n";
        }
    }

    oss << "====================================================================\n";
    return oss.str();
}

bool AnalyticsEngine::exportReports(const std::string& reports_dir,
                                    const std::string& tag,
                                    const FullAnalyticsReport& report,
                                    const std::vector<BacktestResult>& results,
                                    std::string& out_error) {
    if (!TimeUtils::ensureDirectory(reports_dir)) {
        out_error = "Unable to create reports directory: " + reports_dir;
        return false;
    }

    // 1. Readable Summary
    {
        std::string path = reports_dir + "/summary_" + tag + ".txt";
        std::ofstream ofs(path.c_str(), std::ios::out | std::ios::trunc);
        if (!ofs.is_open()) {
            out_error = "Failed to write summary report: " + path;
            return false;
        }
        ofs << formatSummaryText(report, results);
    }

    // 2. Detailed Trades CSV
    {
        std::string path = reports_dir + "/trades_" + tag + ".csv";
        std::ofstream ofs(path.c_str(), std::ios::out | std::ios::trunc);
        if (!ofs.is_open()) {
            out_error = "Failed to write trades CSV: " + path;
            return false;
        }
        if (report.any_synthetic_data) {
            ofs << "# SYNTHETIC SAMPLE DATA BACKTEST - NOT REAL PERFORMANCE\n";
        }
        ofs << "trade_id,instrument,execution_mode,regime,option_type,option_symbol,expiry,strike,"
            << "lots,lot_size,fvg_id,entry_seq_on_fvg,fvg_mitigated,fvg_lower,fvg_upper,"
            << "entry_time_ist,exit_time_ist,entry_index,exit_index,index_structural_sl,"
            << "has_index_target,index_structural_target,entry_opt_prem,exit_opt_prem,"
            << "opt_sl,opt_target,exit_reason,index_points_pnl,option_points_pnl,"
            << "gross_pnl_inr,charges_inr,net_pnl_inr,target_conflict,conflict_detail,"
            << "conservative_intrabar_sl\n";

        for (size_t r = 0; r < results.size(); ++r) {
            for (size_t i = 0; i < results[r].trades.size(); ++i) {
                const TradeRecord& t = results[r].trades[i];
                ofs << t.trade_id << ","
                    << instrumentToString(t.instrument) << ","
                    << executionModeToString(t.execution_mode) << ","
                    << setupRegimeToString(t.regime) << ","
                    << optionTypeToString(t.option_type) << ","
                    << csvEscape(t.option_symbol) << ","
                    << csvEscape(t.expiry) << ","
                    << std::fixed << std::setprecision(2) << t.strike << ","
                    << t.lots << ","
                    << t.lot_size << ","
                    << t.fvg_id << ","
                    << t.entry_sequence_on_fvg << ","
                    << (t.fvg_was_mitigated ? "true" : "false") << ","
                    << t.fvg_lower << ","
                    << t.fvg_upper << ","
                    << TimeUtils::formatIstDateTime(t.entry_timestamp) << ","
                    << TimeUtils::formatIstDateTime(t.exit_timestamp) << ","
                    << t.entry_index_price << ","
                    << t.exit_index_price << ","
                    << t.index_structural_sl << ","
                    << (t.has_index_structural_target ? "true" : "false") << ","
                    << t.index_structural_target << ","
                    << t.entry_option_premium << ","
                    << t.exit_option_premium << ","
                    << t.option_premium_sl << ","
                    << t.option_premium_target << ","
                    << exitReasonToString(t.exit_reason) << ","
                    << t.index_points_pnl << ","
                    << t.option_points_pnl << ","
                    << t.gross_pnl_inr << ","
                    << t.charges_inr << ","
                    << t.net_pnl_inr << ","
                    << (t.target_conflict_detected ? "true" : "false") << ","
                    << csvEscape(t.target_conflict_detail) << ","
                    << (t.conservative_intrabar_sl_assumed ? "true" : "false") << "\n";
            }
        }
    }

    // 3. Rejected Signals CSV
    {
        std::string path = reports_dir + "/rejected_signals_" + tag + ".csv";
        std::ofstream ofs(path.c_str(), std::ios::out | std::ios::trunc);
        if (!ofs.is_open()) {
            out_error = "Failed to write rejected signals CSV: " + path;
            return false;
        }
        ofs << "timestamp_ist,instrument,regime,option_type,fvg_id,entry_index_price,stage,reason\n";
        for (size_t r = 0; r < results.size(); ++r) {
            for (size_t i = 0; i < results[r].rejected_signals.size(); ++i) {
                const RejectedSignal& rej = results[r].rejected_signals[i];
                ofs << TimeUtils::formatIstDateTime(rej.timestamp) << ","
                    << instrumentToString(rej.instrument) << ","
                    << setupRegimeToString(rej.regime) << ","
                    << optionTypeToString(rej.option_type) << ","
                    << rej.fvg_id << ","
                    << std::fixed << std::setprecision(2) << rej.entry_index_price << ","
                    << csvEscape(rej.stage) << ","
                    << csvEscape(rej.reason) << "\n";
            }
        }
    }

    // 4. Daily Performance CSV
    {
        std::string path = reports_dir + "/daily_performance_" + tag + ".csv";
        std::ofstream ofs(path.c_str(), std::ios::out | std::ios::trunc);
        if (!ofs.is_open()) {
            out_error = "Failed to write daily performance CSV: " + path;
            return false;
        }
        ofs << "date_ist,total_trades,winning_trades,losing_trades,win_rate_pct,"
            << "index_points_pnl,gross_profit_inr,gross_loss_inr,charges_inr,net_pnl_inr\n";
        for (size_t i = 0; i < report.daily_performance.size(); ++i) {
            const PeriodPerformance& pp = report.daily_performance[i];
            ofs << pp.period_key << ","
                << pp.metrics.total_trades << ","
                << pp.metrics.winning_trades << ","
                << pp.metrics.losing_trades << ","
                << std::fixed << std::setprecision(2) << pp.metrics.win_rate_pct << ","
                << pp.metrics.total_index_points << ","
                << pp.metrics.gross_profit_inr << ","
                << pp.metrics.gross_loss_inr << ","
                << pp.metrics.total_charges_inr << ","
                << pp.metrics.net_profit_inr << "\n";
        }
    }

    // 5. Monthly Performance CSV
    {
        std::string path = reports_dir + "/monthly_performance_" + tag + ".csv";
        std::ofstream ofs(path.c_str(), std::ios::out | std::ios::trunc);
        if (!ofs.is_open()) {
            out_error = "Failed to write monthly performance CSV: " + path;
            return false;
        }
        ofs << "month_ist,total_trades,winning_trades,losing_trades,win_rate_pct,"
            << "index_points_pnl,gross_profit_inr,gross_loss_inr,charges_inr,net_pnl_inr\n";
        for (size_t i = 0; i < report.monthly_performance.size(); ++i) {
            const PeriodPerformance& pp = report.monthly_performance[i];
            ofs << pp.period_key << ","
                << pp.metrics.total_trades << ","
                << pp.metrics.winning_trades << ","
                << pp.metrics.losing_trades << ","
                << std::fixed << std::setprecision(2) << pp.metrics.win_rate_pct << ","
                << pp.metrics.total_index_points << ","
                << pp.metrics.gross_profit_inr << ","
                << pp.metrics.gross_loss_inr << ","
                << pp.metrics.total_charges_inr << ","
                << pp.metrics.net_profit_inr << "\n";
        }
    }

    return true;
}

} // namespace trading
