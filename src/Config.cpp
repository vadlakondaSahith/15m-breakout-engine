#include "Config.h"
#include "Json.h"
#include "TimeUtils.h"

#include <algorithm>
#include <cctype>

namespace trading {

namespace {

std::string toUpper(const std::string& s) {
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[i])));
    }
    return out;
}

TargetPolicy parseTargetPolicy(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "FIRST_TARGET_WINS") return TargetPolicy::FIRST_TARGET_WINS;
    if (u == "INDEX_STRUCTURAL_PRIORITY") return TargetPolicy::INDEX_STRUCTURAL_PRIORITY;
    if (u == "REQUIRE_BOTH_TARGETS") return TargetPolicy::REQUIRE_BOTH_TARGETS;
    return TargetPolicy::OPTION_PREMIUM_PRIORITY;
}

StopLossPolicy parseSlPolicy(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "OPTION_SL_ONLY") return StopLossPolicy::OPTION_SL_ONLY;
    if (u == "INDEX_SL_ONLY") return StopLossPolicy::INDEX_SL_ONLY;
    return StopLossPolicy::BOTH_ACTIVE_FIRST_HIT;
}

BreakoutFailureCondition parseFailureCondition(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "ANY_NET_LOSS_EXIT") return BreakoutFailureCondition::ANY_NET_LOSS_EXIT;
    return BreakoutFailureCondition::STOP_LOSS_EXECUTED;
}

TimestampConvention parseTimestampConvention(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "BAR_CLOSE") return TimestampConvention::BAR_CLOSE;
    return TimestampConvention::BAR_OPEN;
}

PositionSizingMode parseSizingMode(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "RISK_PER_TRADE") return PositionSizingMode::RISK_PER_TRADE;
    return PositionSizingMode::FIXED_LOTS;
}

DuplicateTimestampPolicy parseDupPolicy(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "KEEP_LAST") return DuplicateTimestampPolicy::KEEP_LAST;
    return DuplicateTimestampPolicy::KEEP_FIRST;
}

MissingOptionDataPolicy parseMissingOptionPolicy(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "MARK_TRADE_UNRESOLVED") return MissingOptionDataPolicy::MARK_TRADE_UNRESOLVED;
    if (u == "NEXT_AVAILABLE_VALID_BAR") return MissingOptionDataPolicy::NEXT_AVAILABLE_VALID_BAR;
    return MissingOptionDataPolicy::ABORT_BACKTEST;
}

ExpiryPreference parseExpiryPref(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "WEEKLY_NEXT") return ExpiryPreference::WEEKLY_NEXT;
    if (u == "MONTHLY") return ExpiryPreference::MONTHLY;
    return ExpiryPreference::WEEKLY_CURRENT;
}

StrikeSelection parseStrikeSelection(const std::string& s) {
    std::string u = toUpper(s);
    if (u == "ITM_1") return StrikeSelection::ITM_1;
    if (u == "ITM_2") return StrikeSelection::ITM_2;
    if (u == "OTM_1") return StrikeSelection::OTM_1;
    if (u == "OTM_2") return StrikeSelection::OTM_2;
    return StrikeSelection::ATM;
}

} // namespace

bool ConfigLoader::loadStrategyConfig(const std::string& path,
                                      StrategyConfig& out_config,
                                      std::string& out_error) {
    JsonValue root;
    if (!JsonValue::parseFile(path, root, out_error)) {
        return false;
    }
    if (!root.isObject()) {
        out_error = "Strategy config root must be a JSON object";
        return false;
    }

    StrategyConfig cfg;

    if (root.hasKey("session")) {
        const JsonValue& sec = root.get("session");
        cfg.timezone = sec.getString("timezone", cfg.timezone);
        cfg.session_start = sec.getString("session_start", cfg.session_start);
        cfg.session_end = sec.getString("session_end", cfg.session_end);
        cfg.opening_range_minutes = sec.getInt("opening_range_minutes", cfg.opening_range_minutes);
        cfg.confirmation_timeframe_minutes = sec.getInt("confirmation_timeframe_minutes", cfg.confirmation_timeframe_minutes);
        cfg.last_entry_time = sec.getString("last_entry_time", cfg.last_entry_time);
        cfg.eod_square_off_time = sec.getString("eod_square_off_time", cfg.eod_square_off_time);
        cfg.timestamp_convention = parseTimestampConvention(sec.getString("timestamp_convention", "BAR_OPEN"));
        cfg.input_tz_offset_minutes = sec.getInt("input_tz_offset_minutes", cfg.input_tz_offset_minutes);
    }

    if (root.hasKey("fvg")) {
        const JsonValue& sec = root.get("fvg");
        cfg.min_fvg_points = sec.getDouble("min_fvg_points", cfg.min_fvg_points);
        cfg.max_entries_per_fvg = sec.getInt("max_entries_per_fvg", cfg.max_entries_per_fvg);
        cfg.count_only_winning_entries_toward_cap = sec.getBool("count_only_winning_entries_toward_cap", cfg.count_only_winning_entries_toward_cap);
        cfg.require_fvg_after_breakout = sec.getBool("require_fvg_after_breakout", cfg.require_fvg_after_breakout);
        cfg.invalidate_fvg_on_regime_change = sec.getBool("invalidate_fvg_on_regime_change", cfg.invalidate_fvg_on_regime_change);
    }

    if (root.hasKey("stops_and_targets")) {
        const JsonValue& sec = root.get("stops_and_targets");
        cfg.structural_sl_buffer_points = sec.getDouble("structural_sl_buffer_points", cfg.structural_sl_buffer_points);
        cfg.option_sl_points = sec.getDouble("option_sl_points", cfg.option_sl_points);
        cfg.option_target_points = sec.getDouble("option_target_points", cfg.option_target_points);
        cfg.target_policy = parseTargetPolicy(sec.getString("target_policy", "OPTION_PREMIUM_PRIORITY"));
        cfg.sl_policy = parseSlPolicy(sec.getString("sl_policy", "BOTH_ACTIVE_FIRST_HIT"));
        cfg.require_previous_session_target = sec.getBool("require_previous_session_target", cfg.require_previous_session_target);
        cfg.conservative_intrabar_execution = sec.getBool("conservative_intrabar_execution", cfg.conservative_intrabar_execution);
    }

    if (root.hasKey("failed_breakout")) {
        const JsonValue& sec = root.get("failed_breakout");
        cfg.enable_failed_breakout = sec.getBool("enable_failed_breakout", cfg.enable_failed_breakout);
        cfg.failure_condition = parseFailureCondition(sec.getString("failure_condition", "STOP_LOSS_EXECUTED"));
    }

    if (root.hasKey("risk")) {
        const JsonValue& sec = root.get("risk");
        cfg.max_daily_loss = sec.getDouble("max_daily_loss", cfg.max_daily_loss);
        cfg.max_daily_index_points_loss = sec.getDouble("max_daily_index_points_loss", cfg.max_daily_index_points_loss);
        cfg.max_trades_per_day = sec.getInt("max_trades_per_day", cfg.max_trades_per_day);
        cfg.max_consecutive_losses = sec.getInt("max_consecutive_losses", cfg.max_consecutive_losses);
        cfg.position_sizing_mode = parseSizingMode(sec.getString("position_sizing_mode", "FIXED_LOTS"));
        cfg.fixed_lots = sec.getInt("fixed_lots", cfg.fixed_lots);
        cfg.risk_per_trade = sec.getDouble("risk_per_trade", cfg.risk_per_trade);
        cfg.max_lots = sec.getInt("max_lots", cfg.max_lots);
        cfg.prevent_duplicate_entries = sec.getBool("prevent_duplicate_entries", cfg.prevent_duplicate_entries);
    }

    if (root.hasKey("data")) {
        const JsonValue& sec = root.get("data");
        cfg.duplicate_timestamp_policy = parseDupPolicy(sec.getString("duplicate_timestamp_policy", "KEEP_FIRST"));
        cfg.missing_option_data_policy = parseMissingOptionPolicy(sec.getString("missing_option_data_policy", "ABORT_BACKTEST"));
        cfg.reports_dir = sec.getString("reports_dir", cfg.reports_dir);
    }

    out_config = cfg;
    return true;
}

bool ConfigLoader::loadInstrumentConfig(const std::string& path,
                                        InstrumentConfig& out_config,
                                        std::string& out_error) {
    JsonValue root;
    if (!JsonValue::parseFile(path, root, out_error)) {
        return false;
    }
    if (!root.isObject()) {
        out_error = "Instrument config root must be a JSON object";
        return false;
    }

    InstrumentConfig cfg;
    cfg.symbol = root.getString("symbol", "");
    cfg.id = stringToInstrument(cfg.symbol);
    cfg.display_name = root.getString("display_name", cfg.symbol);
    cfg.exchange = root.getString("exchange", "");
    cfg.lot_size = root.getInt("lot_size", cfg.lot_size);
    cfg.strike_step = root.getDouble("strike_step", cfg.strike_step);
    cfg.expiry_preference = parseExpiryPref(root.getString("expiry_preference", "WEEKLY_CURRENT"));
    cfg.strike_selection = parseStrikeSelection(root.getString("strike_selection", "ATM"));
    cfg.option_symbol_format = root.getString("option_symbol_format", cfg.option_symbol_format);
    cfg.premium_data_source = root.getString("premium_data_source", cfg.premium_data_source);

    if (root.hasKey("contract_specifications")) {
        const JsonValue& specs = root.get("contract_specifications");
        if (specs.isArray()) {
            const JsonValue::Array& arr = specs.asArray();
            for (size_t i = 0; i < arr.size(); ++i) {
                const JsonValue& item = arr[i];
                if (!item.isObject()) continue;
                ContractSpecPeriod sp;
                sp.underlying = item.getString("underlying", cfg.symbol);
                sp.effective_from = item.getString("effective_from", "");
                sp.effective_to = item.getString("effective_to", "");
                sp.lot_size = item.getInt("lot_size", 0);
                sp.strike_step = item.getDouble("strike_step", 0.0);
                if (item.hasKey("expiry_schedule") && item.get("expiry_schedule").isArray()) {
                    const JsonValue::Array& exps = item.get("expiry_schedule").asArray();
                    for (size_t j = 0; j < exps.size(); ++j) {
                        if (exps[j].isString()) {
                            sp.expiry_schedule.push_back(exps[j].asString());
                        }
                    }
                }
                cfg.contract_specifications.push_back(sp);
            }
        }
    }

    if (root.hasKey("data_paths")) {
        const JsonValue& dp = root.get("data_paths");
        cfg.data_1m_path = dp.getString("candles_1m", "");
        cfg.data_15m_path = dp.getString("candles_15m", "");
        cfg.options_data_path = dp.getString("options_ohlc", "");
        cfg.is_synthetic_data = dp.getBool("is_synthetic_data", false);
    }

    if (root.hasKey("charges")) {
        const JsonValue& ch = root.get("charges");
        cfg.charges.brokerage_per_order = ch.getDouble("brokerage_per_order", cfg.charges.brokerage_per_order);
        cfg.charges.stt_sell_percent = ch.getDouble("stt_sell_percent", cfg.charges.stt_sell_percent);
        cfg.charges.exchange_txn_percent = ch.getDouble("exchange_txn_percent", cfg.charges.exchange_txn_percent);
        cfg.charges.sebi_turnover_percent = ch.getDouble("sebi_turnover_percent", cfg.charges.sebi_turnover_percent);
        cfg.charges.stamp_duty_buy_percent = ch.getDouble("stamp_duty_buy_percent", cfg.charges.stamp_duty_buy_percent);
        cfg.charges.gst_percent = ch.getDouble("gst_percent", cfg.charges.gst_percent);
        cfg.charges.slippage_points = ch.getDouble("slippage_points", cfg.charges.slippage_points);
    }

    out_config = cfg;
    return true;
}

ValidationResult ConfigLoader::validate(const StrategyConfig& s, const InstrumentConfig* inst) {
    ValidationResult res;

    int start_m = 0, end_m = 0, last_entry_m = 0, eod_m = 0;
    if (!TimeUtils::parseHHMM(s.session_start, start_m)) {
        res.errors.push_back("Invalid session_start format (expected HH:MM): " + s.session_start);
    }
    if (!TimeUtils::parseHHMM(s.session_end, end_m)) {
        res.errors.push_back("Invalid session_end format (expected HH:MM): " + s.session_end);
    }
    if (!TimeUtils::parseHHMM(s.last_entry_time, last_entry_m)) {
        res.errors.push_back("Invalid last_entry_time format (expected HH:MM): " + s.last_entry_time);
    }
    if (!TimeUtils::parseHHMM(s.eod_square_off_time, eod_m)) {
        res.errors.push_back("Invalid eod_square_off_time format (expected HH:MM): " + s.eod_square_off_time);
    }

    if (res.errors.empty()) {
        if (start_m >= end_m) {
            res.errors.push_back("session_start must be before session_end");
        }
        if (last_entry_m <= start_m + s.opening_range_minutes) {
            res.errors.push_back("last_entry_time must be after opening range completion");
        }
        if (eod_m < last_entry_m || eod_m > end_m) {
            res.errors.push_back("eod_square_off_time must be between last_entry_time and session_end");
        }
    }

    if (s.opening_range_minutes != 15) {
        res.warnings.push_back("opening_range_minutes differs from standard 15-minute specification");
    }
    if (s.confirmation_timeframe_minutes != 1) {
        res.warnings.push_back("confirmation_timeframe_minutes differs from standard 1-minute specification");
    }
    if (s.max_entries_per_fvg < 1 || s.max_entries_per_fvg > 2) {
        res.errors.push_back("max_entries_per_fvg must be 1 or 2 per strategy rules");
    }
    if (s.min_fvg_points < 0.0) {
        res.errors.push_back("min_fvg_points cannot be negative");
    }
    if (s.option_sl_points <= 0.0) {
        res.errors.push_back("option_sl_points must be positive");
    }
    if (s.option_target_points <= 0.0) {
        res.errors.push_back("option_target_points must be positive");
    }
    if (s.max_daily_loss <= 0.0) {
        res.errors.push_back("max_daily_loss must be positive");
    }
    if (s.max_trades_per_day <= 0) {
        res.errors.push_back("max_trades_per_day must be positive");
    }
    if (s.max_consecutive_losses <= 0) {
        res.errors.push_back("max_consecutive_losses must be positive");
    }
    if (s.fixed_lots <= 0 || s.max_lots < s.fixed_lots) {
        res.errors.push_back("Invalid lot sizing bounds (fixed_lots > 0 and max_lots >= fixed_lots required)");
    }

    if (inst != nullptr) {
        if (inst->id == InstrumentId::UNKNOWN) {
            res.errors.push_back("Unsupported or unknown instrument symbol: " + inst->symbol);
        }
        if (inst->lot_size <= 0) {
            res.errors.push_back("Instrument lot_size must be positive");
        }
        if (inst->strike_step <= 0.0) {
            res.errors.push_back("Instrument strike_step must be positive");
        }
        if (inst->data_1m_path.empty()) {
            res.errors.push_back("Instrument candles_1m data path is empty");
        }
        if (inst->contract_specifications.empty()) {
            res.warnings.push_back("No effective-dated contract_specifications configured for " + inst->symbol +
                                   "; fallback default lot_size/strike_step will be used with warnings");
        } else {
            for (size_t i = 0; i < inst->contract_specifications.size(); ++i) {
                const ContractSpecPeriod& sp = inst->contract_specifications[i];
                if (sp.lot_size <= 0) {
                    res.errors.push_back("Contract specification lot_size must be positive");
                }
                if (sp.strike_step <= 0.0) {
                    res.errors.push_back("Contract specification strike_step must be positive");
                }
                if (!sp.effective_from.empty() && !sp.effective_to.empty() &&
                    sp.effective_from > sp.effective_to) {
                    res.errors.push_back("Contract specification effective_from > effective_to for " + sp.underlying);
                }
            }
        }
        if (inst->options_data_path.empty()) {
            res.warnings.push_back("No options_ohlc path configured for " + inst->symbol +
                                   "; backtest will run in SIGNAL-ONLY underlying index mode");
        }
    }

    res.valid = res.errors.empty();
    return res;
}

std::string ConfigLoader::targetPolicyToString(TargetPolicy p) {
    switch (p) {
        case TargetPolicy::FIRST_TARGET_WINS: return "FIRST_TARGET_WINS";
        case TargetPolicy::OPTION_PREMIUM_PRIORITY: return "OPTION_PREMIUM_PRIORITY";
        case TargetPolicy::INDEX_STRUCTURAL_PRIORITY: return "INDEX_STRUCTURAL_PRIORITY";
        case TargetPolicy::REQUIRE_BOTH_TARGETS: return "REQUIRE_BOTH_TARGETS";
    }
    return "OPTION_PREMIUM_PRIORITY";
}

std::string ConfigLoader::slPolicyToString(StopLossPolicy p) {
    switch (p) {
        case StopLossPolicy::BOTH_ACTIVE_FIRST_HIT: return "BOTH_ACTIVE_FIRST_HIT";
        case StopLossPolicy::OPTION_SL_ONLY: return "OPTION_SL_ONLY";
        case StopLossPolicy::INDEX_SL_ONLY: return "INDEX_SL_ONLY";
    }
    return "BOTH_ACTIVE_FIRST_HIT";
}

std::string ConfigLoader::failureConditionToString(BreakoutFailureCondition c) {
    switch (c) {
        case BreakoutFailureCondition::STOP_LOSS_EXECUTED: return "STOP_LOSS_EXECUTED";
        case BreakoutFailureCondition::ANY_NET_LOSS_EXIT: return "ANY_NET_LOSS_EXIT";
    }
    return "STOP_LOSS_EXECUTED";
}

std::string ConfigLoader::expiryPrefToString(ExpiryPreference e) {
    switch (e) {
        case ExpiryPreference::WEEKLY_CURRENT: return "WEEKLY_CURRENT";
        case ExpiryPreference::WEEKLY_NEXT: return "WEEKLY_NEXT";
        case ExpiryPreference::MONTHLY: return "MONTHLY";
    }
    return "WEEKLY_CURRENT";
}

std::string ConfigLoader::strikeSelectionToString(StrikeSelection s) {
    switch (s) {
        case StrikeSelection::ATM: return "ATM";
        case StrikeSelection::ITM_1: return "ITM_1";
        case StrikeSelection::ITM_2: return "ITM_2";
        case StrikeSelection::OTM_1: return "OTM_1";
        case StrikeSelection::OTM_2: return "OTM_2";
    }
    return "ATM";
}

std::string ConfigLoader::missingOptionPolicyToString(MissingOptionDataPolicy p) {
    switch (p) {
        case MissingOptionDataPolicy::ABORT_BACKTEST: return "ABORT_BACKTEST";
        case MissingOptionDataPolicy::MARK_TRADE_UNRESOLVED: return "MARK_TRADE_UNRESOLVED";
        case MissingOptionDataPolicy::NEXT_AVAILABLE_VALID_BAR: return "NEXT_AVAILABLE_VALID_BAR";
    }
    return "ABORT_BACKTEST";
}

} // namespace trading
