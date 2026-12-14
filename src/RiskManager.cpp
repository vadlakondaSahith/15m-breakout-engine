#include "RiskManager.h"
#include "TimeUtils.h"

#include <algorithm>
#include <cmath>

namespace trading {

RiskManager::RiskManager(const StrategyConfig& config)
    : config_(config),
      session_start_min_(555),
      or_end_min_(570),
      last_entry_min_(900),
      eod_square_off_min_(920),
      current_day_key_(0),
      trades_today_(0),
      consecutive_losses_(0),
      daily_realized_pnl_inr_(0.0),
      daily_realized_index_pts_(0.0) {
    TimeUtils::parseHHMM(config_.session_start, session_start_min_);
    or_end_min_ = session_start_min_ + config_.opening_range_minutes;
    TimeUtils::parseHHMM(config_.last_entry_time, last_entry_min_);
    TimeUtils::parseHHMM(config_.eod_square_off_time, eod_square_off_min_);
}

void RiskManager::onNewSession(int session_date_key) {
    if (current_day_key_ == session_date_key) return;
    current_day_key_ = session_date_key;
    trades_today_ = 0;
    consecutive_losses_ = 0;
    daily_realized_pnl_inr_ = 0.0;
    daily_realized_index_pts_ = 0.0;
}

RiskCheckResult RiskManager::evaluateSignal(const TradeSignal& signal,
                                            int lot_size,
                                            bool has_option_premium,
                                            bool has_open_position,
                                            int current_fvg_entries) const {
    RiskCheckResult res;

    if (config_.prevent_duplicate_entries && has_open_position) {
        res.rejection_reason = "Duplicate-entry protection: an open position already exists";
        return res;
    }

    if (current_fvg_entries >= config_.max_entries_per_fvg) {
        res.rejection_reason = "Max entries per FVG limit reached";
        return res;
    }

    int sig_min = TimeUtils::istMinutesOfDay(signal.timestamp);
    if (sig_min < or_end_min_) {
        res.rejection_reason = "Entry attempted before opening range completion";
        return res;
    }
    if (sig_min > last_entry_min_) {
        res.rejection_reason = "Entry signal occurred past configured last_entry_time (" +
                               config_.last_entry_time + " IST)";
        return res;
    }

    if (trades_today_ >= config_.max_trades_per_day) {
        res.rejection_reason = "Maximum trades per day limit reached";
        return res;
    }

    if (consecutive_losses_ >= config_.max_consecutive_losses) {
        res.rejection_reason = "Maximum consecutive losses limit reached";
        return res;
    }

    if (has_option_premium) {
        if (daily_realized_pnl_inr_ <= -config_.max_daily_loss) {
            res.rejection_reason = "Maximum daily loss limit (INR) reached";
            return res;
        }
    } else {
        if (daily_realized_index_pts_ <= -config_.max_daily_index_points_loss) {
            res.rejection_reason = "Maximum daily loss limit (index points) reached";
            return res;
        }
    }

    int lots = config_.fixed_lots;
    if (config_.position_sizing_mode == PositionSizingMode::RISK_PER_TRADE && has_option_premium) {
        double risk_per_lot = config_.option_sl_points * static_cast<double>(lot_size);
        if (risk_per_lot <= 0.0) {
            res.rejection_reason = "Invalid option risk per lot calculation";
            return res;
        }
        int computed = static_cast<int>(std::floor(config_.risk_per_trade / risk_per_lot));
        if (computed < 1) {
            res.rejection_reason = "Configured risk_per_trade is insufficient for even 1 lot at option SL";
            return res;
        }
        lots = std::min(computed, config_.max_lots);
    } else {
        lots = std::min(std::max(1, config_.fixed_lots), config_.max_lots);
    }

    res.approved = true;
    res.approved_lots = lots;
    return res;
}

void RiskManager::recordTradeOpened() {
    ++trades_today_;
}

void RiskManager::recordTradeClosed(double net_pnl_inr,
                                    double index_points_pnl,
                                    bool has_option_premium) {
    daily_realized_pnl_inr_ += net_pnl_inr;
    daily_realized_index_pts_ += index_points_pnl;

    double metric = has_option_premium ? net_pnl_inr : index_points_pnl;
    if (metric < 0.0) {
        ++consecutive_losses_;
    } else if (metric > 0.0) {
        consecutive_losses_ = 0;
    }
}

bool RiskManager::shouldForceEodSquareOff(int64_t timestamp) const {
    return TimeUtils::istMinutesOfDay(timestamp) >= eod_square_off_min_;
}

} // namespace trading
