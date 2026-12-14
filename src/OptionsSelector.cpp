#include "OptionsSelector.h"
#include "TimeUtils.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <sstream>

namespace trading {

namespace {

std::string normalizeUpper(const std::string& s) {
    std::string out = TimeUtils::trim(s);
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[i])));
    }
    return out;
}

} // namespace

OptionsSelector::OptionsSelector(const InstrumentConfig& inst_config,
                                 const StrategyConfig& strategy_config)
    : inst_config_(inst_config), strategy_config_(strategy_config) {}

bool OptionsSelector::isValidDateString(const std::string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (d[i] < '0' || d[i] > '9') return false;
    }
    int mm = (d[5] - '0') * 10 + (d[6] - '0');
    int dd = (d[8] - '0') * 10 + (d[9] - '0');
    return mm >= 1 && mm <= 12 && dd >= 1 && dd <= 31;
}

void OptionsSelector::loadHistoricalOptions(const std::vector<OptionCandle>& option_candles) {
    by_symbol_.clear();
    contract_meta_by_symbol_.clear();
    invalidated_symbols_.clear();
    contracts_.clear();
    metadata_errors_.clear();
    excluded_other_underlying_ = 0;

    const std::string target_underlying = normalizeUpper(inst_config_.symbol);

    for (size_t i = 0; i < option_candles.size(); ++i) {
        const OptionCandle& oc = option_candles[i];
        std::string row_underlying = normalizeUpper(oc.underlying);

        // Rule A: Fail safely when underlying metadata is missing rather than guessing.
        if (row_underlying.empty()) {
            metadata_errors_.push_back("Missing underlying metadata for option symbol: " + oc.symbol);
            invalidated_symbols_.insert(oc.symbol);
            continue;
        }

        // Rule A: Never mix contracts from other underlying instruments.
        if (row_underlying != target_underlying) {
            ++excluded_other_underlying_;
            continue;
        }

        // Rule D/E: Require valid YYYY-MM-DD expiry and valid positive strike/OHLC.
        if (!isValidDateString(oc.expiry) || !oc.isValid()) {
            metadata_errors_.push_back("Invalid option candle or expiry metadata for symbol: " + oc.symbol);
            invalidated_symbols_.insert(oc.symbol);
            continue;
        }

        if (invalidated_symbols_.find(oc.symbol) != invalidated_symbols_.end()) {
            continue;
        }

        // Rule E: Detect conflicting contract metadata across rows for the same symbol.
        std::map<std::string, ContractMeta>::const_iterator mit = contract_meta_by_symbol_.find(oc.symbol);
        if (mit != contract_meta_by_symbol_.end()) {
            const ContractMeta& prev = mit->second;
            if (prev.underlying != row_underlying ||
                prev.expiry != oc.expiry ||
                std::fabs(prev.strike - oc.strike) > 1e-6 ||
                prev.option_type != oc.option_type) {
                metadata_errors_.push_back("Conflicting metadata detected for option symbol: " + oc.symbol);
                invalidated_symbols_.insert(oc.symbol);
                by_symbol_.erase(oc.symbol);
                contract_meta_by_symbol_.erase(oc.symbol);
                continue;
            }
        } else {
            ContractMeta meta;
            meta.underlying = row_underlying;
            meta.symbol = oc.symbol;
            meta.expiry = oc.expiry;
            meta.strike = oc.strike;
            meta.option_type = oc.option_type;
            contract_meta_by_symbol_[oc.symbol] = meta;
        }

        by_symbol_[oc.symbol][oc.timestamp] = oc;
    }

    for (std::map<std::string, ContractMeta>::const_iterator it = contract_meta_by_symbol_.begin();
         it != contract_meta_by_symbol_.end(); ++it) {
        contracts_.push_back(it->second);
    }
}

double OptionsSelector::computeTargetStrike(double spot_price, OptionType type, double strike_step) const {
    double step = strike_step > 0.0 ? strike_step : 50.0;
    double atm = std::round(spot_price / step) * step;

    int offset_steps = 0;
    switch (inst_config_.strike_selection) {
        case StrikeSelection::ATM:   offset_steps = 0; break;
        case StrikeSelection::ITM_1: offset_steps = (type == OptionType::CE) ? -1 : 1; break;
        case StrikeSelection::ITM_2: offset_steps = (type == OptionType::CE) ? -2 : 2; break;
        case StrikeSelection::OTM_1: offset_steps = (type == OptionType::CE) ? 1 : -1; break;
        case StrikeSelection::OTM_2: offset_steps = (type == OptionType::CE) ? 2 : -2; break;
    }
    return atm + static_cast<double>(offset_steps) * step;
}

double OptionsSelector::computeTargetStrike(double spot_price, OptionType type) const {
    return computeTargetStrike(spot_price, type, inst_config_.strike_step);
}

std::string OptionsSelector::formatConceptualSymbol(const std::string& date_str,
                                                    double strike,
                                                    OptionType type) const {
    std::ostringstream oss;
    oss << inst_config_.symbol << "_" << date_str << "_"
        << static_cast<long long>(std::llround(strike)) << "_"
        << optionTypeToString(type);
    return oss.str();
}

std::string OptionsSelector::resolveTargetExpiry(const std::vector<std::string>& non_expired_sorted,
                                                 const std::vector<std::string>& schedule,
                                                 ExpiryPreference pref,
                                                 const std::string& trade_date,
                                                 std::string& out_error) {
    // Build canonical sorted non-expired expiry list:
    // If an explicit expiry_schedule is provided, use its non-expired dates on/after trade_date;
    // otherwise use dataset expiries (already filtered non-expired by caller).
    std::vector<std::string> ref_expiries;
    if (!schedule.empty()) {
        std::set<std::string> uniq;
        for (size_t i = 0; i < schedule.size(); ++i) {
            if (isValidDateString(schedule[i]) && schedule[i] >= trade_date) {
                uniq.insert(schedule[i]);
            }
        }
        ref_expiries.assign(uniq.begin(), uniq.end());
    } else {
        ref_expiries = non_expired_sorted;
    }

    if (ref_expiries.empty()) {
        out_error = "No non-expired expiry dates available on or after " + trade_date;
        return "";
    }

    if (pref == ExpiryPreference::WEEKLY_CURRENT) {
        // Nearest valid eligible expiry on/after trade_date (first in sorted list).
        return ref_expiries[0];
    }

    if (pref == ExpiryPreference::WEEKLY_NEXT) {
        // Next eligible weekly expiry after the current eligible weekly expiry.
        if (ref_expiries.size() < 2) {
            out_error = "WEEKLY_NEXT expiry unavailable (fewer than 2 future expiries on/after " + trade_date + ")";
            return "";
        }
        return ref_expiries[1];
    }

    // MONTHLY:
    // Identify the monthly expiry = last expiry date within the earliest non-expired
    // calendar month (YYYY-MM). In Indian index derivatives, the monthly expiry is the
    // final Thursday/expiry date of that month cycle.
    std::string active_month = ref_expiries[0].substr(0, 7);
    std::string monthly_expiry;
    for (size_t i = 0; i < ref_expiries.size(); ++i) {
        if (ref_expiries[i].substr(0, 7) == active_month) {
            monthly_expiry = ref_expiries[i]; // keep overwriting to get the LAST one in this month
        } else if (ref_expiries[i].substr(0, 7) > active_month) {
            break; // sorted, so no more dates in active_month
        }
    }

    if (monthly_expiry.empty()) {
        out_error = "MONTHLY expiry unavailable for cycle " + active_month;
        return "";
    }
    return monthly_expiry;
}

SelectedOptionContract OptionsSelector::selectContract(const TradeSignal& signal) const {
    SelectedOptionContract out;
    out.underlying = inst_config_.symbol;
    out.option_type = signal.option_type;

    // Entry happens at confirmation candle close, so the candle whose close gave the signal
    // has open timestamp = signal.timestamp - confirmation_tf_seconds.
    int64_t bar_open_ts = signal.timestamp - static_cast<int64_t>(strategy_config_.confirmation_timeframe_minutes) * 60LL;
    std::string trade_date = TimeUtils::formatIstDate(bar_open_ts);

    ResolvedContractSpec spec = inst_config_.resolveSpecForDate(trade_date);
    out.lot_size = spec.lot_size;
    out.strike_step = spec.strike_step;
    out.used_fallback_contract_spec = !spec.found_effective_spec;
    out.spec_warning = spec.warning;

    if (signal.option_type == OptionType::NONE) {
        out.selection_rejected = true;
        out.note = "Invalid signal option_type (NONE)";
        return out;
    }

    double target_strike = computeTargetStrike(signal.entry_index_price, signal.option_type, spec.strike_step);
    out.strike = target_strike;

    // Validate strike alignment against strike_step
    if (target_strike <= 0.0 || spec.strike_step <= 0.0) {
        out.selection_rejected = true;
        out.note = "Invalid target strike or strike_step";
        return out;
    }
    double step_rem = std::fmod(target_strike, spec.strike_step);
    if (step_rem > 1e-6 && std::fabs(step_rem - spec.strike_step) > 1e-6) {
        out.selection_rejected = true;
        out.note = "Target strike not aligned with strike_step";
        return out;
    }

    if (contracts_.empty()) {
        // Distinguish "no historical option chain was loaded" (Signal-Only fallback)
        // vs "historical option chain had only invalid/other-underlying data"
        if (!metadata_errors_.empty() || excluded_other_underlying_ > 0) {
            out.selection_rejected = true;
            out.has_historical_premium = false;
            out.expiry = ConfigLoader::expiryPrefToString(inst_config_.expiry_preference);
            out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
            out.note = "No valid " + inst_config_.symbol + " option contracts after underlying/metadata filtering";
            return out;
        }
        out.has_historical_premium = false;
        out.expiry = ConfigLoader::expiryPrefToString(inst_config_.expiry_preference);
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = "No historical options dataset loaded; running in SIGNAL-ONLY index mode";
        return out;
    }

    // Collect all non-expired expiries for this underlying & option type (excluding expired contracts)
    std::set<std::string> available_expiries_set;
    for (size_t i = 0; i < contracts_.size(); ++i) {
        const ContractMeta& cm = contracts_[i];
        if (cm.underlying != normalizeUpper(inst_config_.symbol)) continue;
        if (cm.option_type != signal.option_type) continue;
        if (cm.expiry < trade_date) continue; // Exclude expired contracts
        available_expiries_set.insert(cm.expiry);
    }

    if (available_expiries_set.empty()) {
        out.selection_rejected = true;
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = "All " + inst_config_.symbol + " " + optionTypeToString(signal.option_type) +
                   " contracts are expired relative to trade date " + trade_date;
        return out;
    }

    std::vector<std::string> non_expired_sorted(available_expiries_set.begin(), available_expiries_set.end());
    std::string exp_err;
    std::string chosen_expiry = resolveTargetExpiry(
        non_expired_sorted, spec.expiry_schedule, inst_config_.expiry_preference, trade_date, exp_err);
    if (chosen_expiry.empty()) {
        out.selection_rejected = true;
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = exp_err;
        return out;
    }

    // Verify chosen_expiry actually exists in available non-expired dataset expiries
    if (available_expiries_set.find(chosen_expiry) == available_expiries_set.end()) {
        out.selection_rejected = true;
        out.expiry = chosen_expiry;
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = "Required expiry " + chosen_expiry + " (" +
                   ConfigLoader::expiryPrefToString(inst_config_.expiry_preference) +
                   ") is unavailable in historical options dataset";
        return out;
    }

    // Exact strike + expiry + option_type + underlying match ONLY (never substitute an arbitrary strike)
    const ContractMeta* exact_match = nullptr;
    for (size_t i = 0; i < contracts_.size(); ++i) {
        const ContractMeta& cm = contracts_[i];
        if (cm.underlying != normalizeUpper(inst_config_.symbol)) continue;
        if (cm.option_type != signal.option_type) continue;
        if (cm.expiry != chosen_expiry) continue;
        if (std::fabs(cm.strike - target_strike) <= 1e-6) {
            exact_match = &cm;
            break;
        }
    }

    if (exact_match == nullptr) {
        out.selection_rejected = true;
        out.expiry = chosen_expiry;
        out.symbol = formatConceptualSymbol(chosen_expiry, target_strike, signal.option_type);
        out.note = "Exact requested strike " + std::to_string(static_cast<long long>(std::llround(target_strike))) +
                   " " + optionTypeToString(signal.option_type) + " for expiry " + chosen_expiry +
                   " does not exist in historical option chain";
        return out;
    }

    const OptionCandle* entry_bar = findOptionCandle(exact_match->symbol, bar_open_ts);
    if (entry_bar == nullptr) {
        out.selection_rejected = true;
        out.entry_candle_missing = true;
        out.symbol = exact_match->symbol;
        out.expiry = exact_match->expiry;
        out.strike = exact_match->strike;
        out.note = "Missing option entry candle at " + TimeUtils::formatIstDateTime(bar_open_ts) +
                   " for contract " + exact_match->symbol;
        return out;
    }

    out.has_historical_premium = true;
    out.selection_rejected = false;
    out.symbol = exact_match->symbol;
    out.expiry = exact_match->expiry;
    out.strike = exact_match->strike;
    // Entry price includes buy-side slippage
    out.entry_premium = entry_bar->close + inst_config_.charges.slippage_points;
    out.option_sl_price = std::max(0.05, out.entry_premium - strategy_config_.option_sl_points);
    out.option_target_price = out.entry_premium + strategy_config_.option_target_points;
    out.note = "Historical option OHLC matched";
    return out;
}

const OptionCandle* OptionsSelector::findOptionCandle(const std::string& symbol,
                                                      int64_t bar_timestamp) const {
    std::map<std::string, std::map<int64_t, OptionCandle> >::const_iterator sit =
        by_symbol_.find(symbol);
    if (sit == by_symbol_.end()) return nullptr;
    std::map<int64_t, OptionCandle>::const_iterator tit = sit->second.find(bar_timestamp);
    if (tit == sit->second.end()) return nullptr;
    return &tit->second;
}

double OptionsSelector::computeTransactionCharges(double entry_premium,
                                                  double exit_premium,
                                                  int total_quantity) const {
    const ChargesConfig& ch = inst_config_.charges;
    double buy_val = entry_premium * static_cast<double>(total_quantity);
    double sell_val = exit_premium * static_cast<double>(total_quantity);
    double turnover = buy_val + sell_val;

    double brokerage = ch.brokerage_per_order * 2.0; // Buy + Sell orders
    double stt = sell_val * (ch.stt_sell_percent / 100.0);
    double exch = turnover * (ch.exchange_txn_percent / 100.0);
    double sebi = turnover * (ch.sebi_turnover_percent / 100.0);
    double stamp = buy_val * (ch.stamp_duty_buy_percent / 100.0);
    double gst = (brokerage + exch + sebi) * (ch.gst_percent / 100.0);

    return brokerage + stt + exch + sebi + stamp + gst;
}

} // namespace trading
