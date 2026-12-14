#include "Backtester.h"
#include "TimeUtils.h"

#include <algorithm>
#include <sstream>

namespace trading {

Backtester::Backtester(const StrategyConfig& strategy_config, Logger* logger)
    : config_(strategy_config), logger_(logger) {}

void Backtester::finalizeTradeClose(TradeRecord& trade,
                                      ExitReason reason,
                                      int64_t exit_ts,
                                      double exit_index_price,
                                      double exit_option_premium,
                                      const OptionsSelector& selector) const {
    trade.exit_reason = reason;
    trade.exit_timestamp = exit_ts;
    trade.exit_index_price = exit_index_price;

    bool is_bullish = (trade.option_type == OptionType::CE);
    trade.index_points_pnl = is_bullish
                                 ? (exit_index_price - trade.entry_index_price)
                                 : (trade.entry_index_price - exit_index_price);

    if (trade.execution_mode == ExecutionMode::OPTIONS_PREMIUM) {
        trade.exit_option_premium = exit_option_premium;
        trade.option_points_pnl = trade.exit_option_premium - trade.entry_option_premium;
        int qty = trade.lots * trade.lot_size;
        trade.gross_pnl_inr = trade.option_points_pnl * static_cast<double>(qty);
        trade.charges_inr = selector.computeTransactionCharges(
            trade.entry_option_premium, trade.exit_option_premium, qty);
        trade.net_pnl_inr = trade.gross_pnl_inr - trade.charges_inr;
    } else {
        // SIGNAL-ONLY index mode: do NOT fabricate option premium P&L
        trade.exit_option_premium = 0.0;
        trade.option_points_pnl = 0.0;
        trade.gross_pnl_inr = 0.0;
        trade.charges_inr = 0.0;
        trade.net_pnl_inr = 0.0;
    }
}

BacktestResult Backtester::run(const MarketDataSet& dataset) const {
    BacktestResult result;
    result.instrument = dataset.instrument;
    result.strategy_config = config_;
    result.has_options_data = dataset.has_options_data;
    result.is_synthetic_data = dataset.is_synthetic;

    if (dataset.candles_1m.empty()) {
        if (logger_) logger_->warn("Backtester", "No 1m candles available for " + dataset.instrument.symbol);
        return result;
    }

    OrbFvgStrategy strategy(dataset.instrument.id, config_);
    bool use_external_15m = (!dataset.candles_15m.empty() && dataset.report_15m.valid_candles > 0);
    strategy.setAutoAggregate15m(!use_external_15m);

    OptionsSelector selector(dataset.instrument, config_);
    if (dataset.has_options_data) {
        selector.loadHistoricalOptions(dataset.option_candles);
    }

    RiskManager risk(config_);

    bool has_open_trade = false;
    TradeRecord open_trade;
    double last_known_opt_close = 0.0;
    int next_trade_id = 1;
    int current_session_day = 0;
    int last_recorded_or_day = 0;
    size_t idx_15m = 0;

    auto closeOpenTrade = [&](ExitReason reason, int64_t exit_ts, double exit_idx, double exit_opt) {
        finalizeTradeClose(open_trade, reason, exit_ts, exit_idx, exit_opt, selector);
        bool is_opt = (open_trade.execution_mode == ExecutionMode::OPTIONS_PREMIUM);

        risk.recordTradeClosed(open_trade.net_pnl_inr, open_trade.index_points_pnl, is_opt);
        strategy.notifyTradeOutcome(open_trade.fvg_id, open_trade.isWinner());
        strategy.notifyTradeClosed(open_trade.regime,
                                   open_trade.isStopLossExit(),
                                   open_trade.primaryPnlMetric(),
                                   open_trade.exit_timestamp);

        if (is_opt) {
            ++result.options_trades_count;
        } else {
            ++result.signal_only_trades_count;
        }

        if (logger_) {
            std::ostringstream oss;
            oss << dataset.instrument.symbol << " Trade #" << open_trade.trade_id
                << " CLOSED (" << exitReasonToString(reason) << ")"
                << " mode=" << executionModeToString(open_trade.execution_mode)
                << " idx_pts=" << open_trade.index_points_pnl;
            if (is_opt) {
                oss << " net_inr=" << open_trade.net_pnl_inr;
            }
            if (open_trade.target_conflict_detected) {
                oss << " [CONFLICT: " << open_trade.target_conflict_detail << "]";
            }
            logger_->info("Backtester", oss.str());
        }

        result.trades.push_back(open_trade);
        has_open_trade = false;
    };

    for (size_t i = 0; i < dataset.candles_1m.size(); ++i) {
        const Candle& bar = dataset.candles_1m[i];
        int bar_day = TimeUtils::istDateKey(bar.timestamp);

        // If trading day rolled forward while a trade was still open, force-close on previous bar at EOD
        if (has_open_trade && bar_day != open_trade.session_date_key && i > 0) {
            const Candle& prev_bar = dataset.candles_1m[i - 1];
            double prev_opt_exit = std::max(0.05, last_known_opt_close - dataset.instrument.charges.slippage_points);
            closeOpenTrade(ExitReason::EOD_SQUARE_OFF, prev_bar.closeTimestamp(), prev_bar.close, prev_opt_exit);
        }

        if (bar_day != current_session_day) {
            // Capture all FVGs generated in the finishing session before Strategy resets them
            if (current_session_day != 0) {
                const std::vector<FairValueGap>& day_fvgs = strategy.fvgTracker().fvgs();
                result.detected_fvgs.insert(result.detected_fvgs.end(), day_fvgs.begin(), day_fvgs.end());
            }
            current_session_day = bar_day;
            risk.onNewSession(bar_day);
        }

        ++result.bars_1m_processed;

        // 1. Evaluate open trade exits strictly on bars AFTER entry_timestamp (no same-bar look-ahead)
        if (has_open_trade && bar.closeTimestamp() > open_trade.entry_timestamp) {
            bool is_bullish = (open_trade.option_type == OptionType::CE);
            bool is_opt_mode = (open_trade.execution_mode == ExecutionMode::OPTIONS_PREMIUM);

            const OptionCandle* opt_bar = nullptr;
            if (is_opt_mode) {
                opt_bar = selector.findOptionCandle(open_trade.option_symbol, bar.timestamp);
                if (opt_bar != nullptr) {
                    last_known_opt_close = opt_bar->close;
                }
            }

            bool hit_index_sl = is_bullish
                                    ? (bar.low <= open_trade.index_structural_sl)
                                    : (bar.high >= open_trade.index_structural_sl);

            bool hit_option_sl = (is_opt_mode && opt_bar != nullptr)
                                     ? (opt_bar->low <= open_trade.option_premium_sl)
                                     : false;

            bool hit_index_tp = open_trade.has_index_structural_target
                                    ? (is_bullish ? (bar.high >= open_trade.index_structural_target)
                                                  : (bar.low <= open_trade.index_structural_target))
                                    : false;

            bool hit_option_tp = (is_opt_mode && opt_bar != nullptr)
                                     ? (opt_bar->high >= open_trade.option_premium_target)
                                     : false;

            if (hit_option_tp) open_trade.option_target_reached_during_trade = true;
            if (hit_index_tp) open_trade.index_target_reached_during_trade = true;

            // Detect structural vs option-premium target conflict
            if (is_opt_mode && open_trade.has_index_structural_target &&
                (hit_option_tp != hit_index_tp)) {
                open_trade.target_conflict_detected = true;
                open_trade.target_conflict_detail =
                    hit_option_tp
                        ? "Option premium target hit while index structural target not yet reached (policy=" +
                              ConfigLoader::targetPolicyToString(config_.target_policy) + ")"
                        : "Index structural target hit while option premium target not yet reached (policy=" +
                              ConfigLoader::targetPolicyToString(config_.target_policy) + ")";
            }

            bool sl_triggered = false;
            ExitReason sl_reason = ExitReason::INDEX_STRUCTURAL_SL;
            if (is_opt_mode) {
                if (config_.sl_policy == StopLossPolicy::BOTH_ACTIVE_FIRST_HIT) {
                    if (hit_option_sl && hit_index_sl) {
                        sl_triggered = true;
                        sl_reason = ExitReason::OPTION_SL;
                    } else if (hit_option_sl) {
                        sl_triggered = true;
                        sl_reason = ExitReason::OPTION_SL;
                    } else if (hit_index_sl) {
                        sl_triggered = true;
                        sl_reason = ExitReason::INDEX_STRUCTURAL_SL;
                    }
                } else if (config_.sl_policy == StopLossPolicy::OPTION_SL_ONLY) {
                    sl_triggered = hit_option_sl;
                    sl_reason = ExitReason::OPTION_SL;
                } else {
                    sl_triggered = hit_index_sl;
                    sl_reason = ExitReason::INDEX_STRUCTURAL_SL;
                }
            } else {
                sl_triggered = hit_index_sl;
                sl_reason = ExitReason::INDEX_STRUCTURAL_SL;
            }

            bool tp_triggered = false;
            ExitReason tp_reason = ExitReason::INDEX_STRUCTURAL_TARGET;
            if (is_opt_mode) {
                switch (config_.target_policy) {
                    case TargetPolicy::FIRST_TARGET_WINS:
                        if (hit_option_tp) {
                            tp_triggered = true;
                            tp_reason = ExitReason::OPTION_TARGET;
                        } else if (hit_index_tp) {
                            tp_triggered = true;
                            tp_reason = ExitReason::INDEX_STRUCTURAL_TARGET;
                        }
                        break;
                    case TargetPolicy::OPTION_PREMIUM_PRIORITY:
                        tp_triggered = hit_option_tp;
                        tp_reason = ExitReason::OPTION_TARGET;
                        break;
                    case TargetPolicy::INDEX_STRUCTURAL_PRIORITY:
                        if (open_trade.has_index_structural_target) {
                            tp_triggered = hit_index_tp;
                            tp_reason = ExitReason::INDEX_STRUCTURAL_TARGET;
                        } else {
                            tp_triggered = hit_option_tp;
                            tp_reason = ExitReason::OPTION_TARGET;
                        }
                        break;
                    case TargetPolicy::REQUIRE_BOTH_TARGETS:
                        if (open_trade.option_target_reached_during_trade &&
                            (!open_trade.has_index_structural_target || open_trade.index_target_reached_during_trade)) {
                            tp_triggered = true;
                            tp_reason = ExitReason::BOTH_TARGETS_MET;
                        }
                        break;
                }
            } else {
                tp_triggered = hit_index_tp;
                tp_reason = ExitReason::INDEX_STRUCTURAL_TARGET;
            }

            // Conservative intrabar assumption: when both SL & TP hit inside the same candle, SL wins.
            if (sl_triggered && tp_triggered && config_.conservative_intrabar_execution) {
                open_trade.conservative_intrabar_sl_assumed = true;
                tp_triggered = false;
            }

            if (sl_triggered) {
                double exit_idx = (sl_reason == ExitReason::INDEX_STRUCTURAL_SL)
                                      ? open_trade.index_structural_sl
                                      : bar.close;
                double exit_opt = 0.0;
                if (is_opt_mode) {
                    double raw_opt = (sl_reason == ExitReason::OPTION_SL)
                                         ? open_trade.option_premium_sl
                                         : (opt_bar ? opt_bar->close : last_known_opt_close);
                    exit_opt = std::max(0.05, raw_opt - dataset.instrument.charges.slippage_points);
                }
                closeOpenTrade(sl_reason, bar.closeTimestamp(), exit_idx, exit_opt);
            } else if (tp_triggered) {
                double exit_idx = (tp_reason == ExitReason::INDEX_STRUCTURAL_TARGET)
                                      ? open_trade.index_structural_target
                                      : bar.close;
                double exit_opt = 0.0;
                if (is_opt_mode) {
                    double raw_opt = (tp_reason == ExitReason::OPTION_TARGET)
                                         ? open_trade.option_premium_target
                                         : (opt_bar ? opt_bar->close : last_known_opt_close);
                    exit_opt = std::max(0.05, raw_opt - dataset.instrument.charges.slippage_points);
                }
                closeOpenTrade(tp_reason, bar.closeTimestamp(), exit_idx, exit_opt);
            } else if (risk.shouldForceEodSquareOff(bar.closeTimestamp())) {
                double exit_opt = 0.0;
                if (is_opt_mode) {
                    double raw_opt = opt_bar ? opt_bar->close : last_known_opt_close;
                    exit_opt = std::max(0.05, raw_opt - dataset.instrument.charges.slippage_points);
                }
                closeOpenTrade(ExitReason::EOD_SQUARE_OFF, bar.closeTimestamp(), bar.close, exit_opt);
            }
        }

        // 2. Feed 1m candle to strategy
        StrategyStepOutput step_out = strategy.on1mCandle(bar);

        // If external 15m candles are used, advance only 15m candles that have COMPLETED by bar.closeTimestamp()
        if (use_external_15m) {
            while (idx_15m < dataset.candles_15m.size() &&
                   dataset.candles_15m[idx_15m].closeTimestamp() <= bar.closeTimestamp()) {
                StrategyStepOutput step15 = strategy.onCompleted15mCandle(dataset.candles_15m[idx_15m]);
                ++result.bars_15m_processed;
                if (step15.or_just_established) {
                    step_out.or_just_established = true;
                }
                ++idx_15m;
            }
        }

        if (step_out.or_just_established &&
            strategy.openingRange().established &&
            strategy.openingRange().session_date_key != last_recorded_or_day) {
            result.session_opening_ranges.push_back(strategy.openingRange());
            last_recorded_or_day = strategy.openingRange().session_date_key;
        }

        for (size_t r = 0; r < step_out.rejections.size(); ++r) {
            result.rejected_signals.push_back(step_out.rejections[r]);
            if (logger_) {
                logger_->debug("Strategy", "Rejected signal: " + step_out.rejections[r].reason);
            }
        }

        // 3. Process any new signals generated at bar.closeTimestamp()
        for (size_t s = 0; s < step_out.signals.size(); ++s) {
            const TradeSignal& sig = step_out.signals[s];

            SelectedOptionContract contract = selector.selectContract(sig);

            const FairValueGap* fvg_ptr = strategy.fvgTracker().findById(sig.fvg_id);
            int cur_fvg_entries = fvg_ptr ? fvg_ptr->successful_entries : 0;

            RiskCheckResult risk_res = risk.evaluateSignal(
                sig,
                dataset.instrument.lot_size,
                contract.has_historical_premium,
                has_open_trade,
                cur_fvg_entries);

            if (!risk_res.approved) {
                RejectedSignal rej;
                rej.timestamp = sig.timestamp;
                rej.instrument = sig.instrument;
                rej.regime = sig.regime;
                rej.option_type = sig.option_type;
                rej.fvg_id = sig.fvg_id;
                rej.entry_index_price = sig.entry_index_price;
                rej.stage = "RISK_MANAGER";
                rej.reason = risk_res.rejection_reason;
                result.rejected_signals.push_back(rej);

                if (logger_) {
                    logger_->info("RiskManager", "Signal rejected at " +
                                  TimeUtils::formatIstDateTime(sig.timestamp) + ": " + rej.reason);
                }
                continue;
            }

            // Open Trade
            TradeRecord tr;
            tr.trade_id = next_trade_id++;
            tr.instrument = sig.instrument;
            tr.execution_mode = contract.has_historical_premium
                                    ? ExecutionMode::OPTIONS_PREMIUM
                                    : ExecutionMode::SIGNAL_ONLY_INDEX;
            tr.regime = sig.regime;
            tr.option_type = sig.option_type;
            tr.fvg_id = sig.fvg_id;
            tr.entry_sequence_on_fvg = sig.entry_sequence_on_fvg;
            tr.fvg_was_mitigated = sig.fvg_was_mitigated;
            tr.fvg_lower = sig.fvg_lower;
            tr.fvg_upper = sig.fvg_upper;

            tr.option_symbol = contract.symbol;
            tr.expiry = contract.expiry;
            tr.strike = contract.strike;
            tr.lots = risk_res.approved_lots;
            tr.lot_size = contract.lot_size;

            tr.entry_timestamp = sig.timestamp;
            tr.session_date_key = TimeUtils::istDateKey(bar.timestamp);

            tr.entry_index_price = sig.entry_index_price;
            tr.index_structural_sl = sig.index_structural_sl;
            tr.has_index_structural_target = sig.has_index_structural_target;
            tr.index_structural_target = sig.index_structural_target;

            if (contract.has_historical_premium) {
                tr.entry_option_premium = contract.entry_premium;
                tr.option_premium_sl = contract.option_sl_price;
                tr.option_premium_target = contract.option_target_price;
                last_known_opt_close = contract.entry_premium;
            }

            open_trade = tr;
            has_open_trade = true;
            risk.recordTradeOpened();
            strategy.notifyEntryExecuted(sig.fvg_id);

            if (logger_) {
                std::ostringstream oss;
                oss << dataset.instrument.symbol << " Trade #" << tr.trade_id
                    << " OPENED [" << setupRegimeToString(tr.regime) << "] "
                    << tr.option_symbol << " lots=" << tr.lots
                    << " idx_entry=" << tr.entry_index_price
                    << " idx_sl=" << tr.index_structural_sl
                    << " fvg_id=" << tr.fvg_id << " (entry #" << tr.entry_sequence_on_fvg << ")";
                if (tr.execution_mode == ExecutionMode::OPTIONS_PREMIUM) {
                    oss << " opt_entry=" << tr.entry_option_premium
                        << " opt_sl=" << tr.option_premium_sl
                        << " opt_tp=" << tr.option_premium_target;
                } else {
                    oss << " [SIGNAL_ONLY_INDEX]";
                }
                logger_->info("Backtester", oss.str());
            }
        }
    }

    // Close any open trade at end of dataset
    if (has_open_trade && !dataset.candles_1m.empty()) {
        const Candle& last_bar = dataset.candles_1m.back();
        double opt_exit = (open_trade.execution_mode == ExecutionMode::OPTIONS_PREMIUM)
                              ? std::max(0.05, last_known_opt_close - dataset.instrument.charges.slippage_points)
                              : 0.0;
        closeOpenTrade(ExitReason::END_OF_DATA, last_bar.closeTimestamp(), last_bar.close, opt_exit);
    }

    // Capture final session FVGs
    const std::vector<FairValueGap>& final_fvgs = strategy.fvgTracker().fvgs();
    result.detected_fvgs.insert(result.detected_fvgs.end(), final_fvgs.begin(), final_fvgs.end());

    return result;
}

} // namespace trading
