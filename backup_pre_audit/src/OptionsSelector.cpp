#include "OptionsSelector.h"
#include "TimeUtils.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>

namespace trading {

OptionsSelector::OptionsSelector(const InstrumentConfig& inst_config,
                                 const StrategyConfig& strategy_config)
    : inst_config_(inst_config), strategy_config_(strategy_config) {}

void OptionsSelector::loadHistoricalOptions(const std::vector<OptionCandle>& option_candles) {
    by_symbol_.clear();
    contracts_.clear();

    std::set<std::string> seen_symbols;
    for (size_t i = 0; i < option_candles.size(); ++i) {
        const OptionCandle& oc = option_candles[i];
        by_symbol_[oc.symbol][oc.timestamp] = oc;
        if (seen_symbols.find(oc.symbol) == seen_symbols.end()) {
            seen_symbols.insert(oc.symbol);
            ContractMeta meta;
            meta.symbol = oc.symbol;
            meta.expiry = oc.expiry;
            meta.strike = oc.strike;
            meta.option_type = oc.option_type;
            contracts_.push_back(meta);
        }
    }
}

double OptionsSelector::computeTargetStrike(double spot_price, OptionType type) const {
    double step = inst_config_.strike_step > 0.0 ? inst_config_.strike_step : 50.0;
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

std::string OptionsSelector::formatConceptualSymbol(const std::string& date_str,
                                                    double strike,
                                                    OptionType type) const {
    std::ostringstream oss;
    oss << inst_config_.symbol << "_" << date_str << "_"
        << static_cast<long long>(std::llround(strike)) << "_"
        << optionTypeToString(type);
    return oss.str();
}

SelectedOptionContract OptionsSelector::selectContract(const TradeSignal& signal) const {
    SelectedOptionContract out;
    out.underlying = inst_config_.symbol;
    out.option_type = signal.option_type;
    out.lot_size = inst_config_.lot_size;

    double target_strike = computeTargetStrike(signal.entry_index_price, signal.option_type);
    out.strike = target_strike;

    // Entry happens at confirmation candle close, so the candle whose close gave the signal
    // has open timestamp = signal.timestamp - 60 (1m bar open).
    int64_t bar_open_ts = signal.timestamp - static_cast<int64_t>(strategy_config_.confirmation_timeframe_minutes) * 60LL;
    std::string trade_date = TimeUtils::formatIstDate(bar_open_ts);

    if (by_symbol_.empty()) {
        out.has_historical_premium = false;
        out.expiry = ConfigLoader::expiryPrefToString(inst_config_.expiry_preference);
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = "No historical options dataset loaded; running in SIGNAL-ONLY index mode";
        return out;
    }

    // Collect candidate contracts matching option_type and expiry >= trade_date (or all if expiry empty)
    std::vector<ContractMeta> candidates;
    std::set<std::string> expiries;
    for (size_t i = 0; i < contracts_.size(); ++i) {
        const ContractMeta& cm = contracts_[i];
        if (cm.option_type != signal.option_type) continue;
        if (!cm.expiry.empty() && cm.expiry < trade_date) continue;

        // Verify this contract actually has a bar at entry bar_open_ts
        if (findOptionCandle(cm.symbol, bar_open_ts) != nullptr) {
            candidates.push_back(cm);
            if (!cm.expiry.empty()) expiries.insert(cm.expiry);
        }
    }

    if (candidates.empty()) {
        out.has_historical_premium = false;
        out.expiry = ConfigLoader::expiryPrefToString(inst_config_.expiry_preference);
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = "No matching historical option candle at timestamp; fallback to SIGNAL-ONLY index mode";
        return out;
    }

    // Choose target expiry from available expiries
    std::string chosen_expiry;
    if (!expiries.empty()) {
        std::vector<std::string> exp_list(expiries.begin(), expiries.end());
        if (inst_config_.expiry_preference == ExpiryPreference::WEEKLY_NEXT && exp_list.size() >= 2) {
            chosen_expiry = exp_list[1];
        } else if (inst_config_.expiry_preference == ExpiryPreference::MONTHLY) {
            chosen_expiry = exp_list.back();
        } else {
            chosen_expiry = exp_list.front();
        }
    }

    // Pick candidate with closest strike to target_strike within chosen expiry
    const ContractMeta* best = nullptr;
    double best_dist = 1e18;
    for (size_t i = 0; i < candidates.size(); ++i) {
        if (!chosen_expiry.empty() && candidates[i].expiry != chosen_expiry) continue;
        double d = std::fabs(candidates[i].strike - target_strike);
        if (d < best_dist) {
            best_dist = d;
            best = &candidates[i];
        }
    }

    if (best == nullptr) {
        best = &candidates[0];
    }

    const OptionCandle* entry_bar = findOptionCandle(best->symbol, bar_open_ts);
    if (entry_bar == nullptr) {
        out.has_historical_premium = false;
        out.symbol = formatConceptualSymbol(trade_date, target_strike, signal.option_type);
        out.note = "Missing option bar at entry timestamp";
        return out;
    }

    out.has_historical_premium = true;
    out.symbol = best->symbol;
    out.expiry = best->expiry;
    out.strike = best->strike;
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
