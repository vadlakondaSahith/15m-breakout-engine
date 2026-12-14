#include "MarketData.h"
#include "TimeUtils.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace trading {

namespace {

std::string toLowerTrim(const std::string& s) {
    std::string t = TimeUtils::trim(s);
    for (size_t i = 0; i < t.size(); ++i) {
        t[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(t[i])));
    }
    return t;
}

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    bool in_quotes = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '"') {
            in_quotes = !in_quotes;
        } else if (c == ',' && !in_quotes) {
            fields.push_back(TimeUtils::trim(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    fields.push_back(TimeUtils::trim(current));
    return fields;
}

bool parseDoubleStrict(const std::string& s, double& out) {
    std::string t = TimeUtils::trim(s);
    if (t.empty()) return false;
    char* end_ptr = nullptr;
    out = std::strtod(t.c_str(), &end_ptr);
    if (end_ptr == t.c_str() || *end_ptr != '\0') return false;
    return std::isfinite(out);
}

int findColumnIndex(const std::vector<std::string>& headers,
                    const std::vector<std::string>& candidates) {
    for (size_t i = 0; i < headers.size(); ++i) {
        std::string h = toLowerTrim(headers[i]);
        for (size_t j = 0; j < candidates.size(); ++j) {
            if (h == candidates[j]) return static_cast<int>(i);
        }
    }
    return -1;
}

OptionType parseOptionTypeStr(const std::string& s) {
    std::string t = toLowerTrim(s);
    if (t == "ce" || t == "call") return OptionType::CE;
    if (t == "pe" || t == "put") return OptionType::PE;
    return OptionType::NONE;
}

} // namespace

bool MarketDataLoader::loadCandlesFromCsv(const std::string& path,
                                          Timeframe timeframe,
                                          TimestampConvention convention,
                                          DuplicateTimestampPolicy dup_policy,
                                          int input_tz_offset_minutes,
                                          int session_start_minutes,
                                          int session_end_minutes,
                                          std::vector<Candle>& out_candles,
                                          DataLoadReport& out_report,
                                          std::string& out_error) {
    out_candles.clear();
    out_report = DataLoadReport();
    out_report.file_path = path;

    std::ifstream ifs(path.c_str(), std::ios::in);
    if (!ifs.is_open()) {
        out_error = "Unable to open CSV file: " + path;
        return false;
    }

    std::string line;
    std::vector<std::string> headers;
    bool header_parsed = false;

    int col_ts = -1, col_date = -1, col_time = -1;
    int col_open = -1, col_high = -1, col_low = -1, col_close = -1, col_vol = -1;

    std::vector<Candle> raw_candles;
    const int64_t tf_seconds = static_cast<int64_t>(timeframe) * 60LL;

    while (std::getline(ifs, line)) {
        std::string trimmed = TimeUtils::trim(line);
        if (trimmed.empty()) continue;

        if (trimmed[0] == '#') {
            std::string lower_comment = toLowerTrim(trimmed);
            if (lower_comment.find("synthetic") != std::string::npos) {
                out_report.marked_synthetic = true;
            }
            continue;
        }

        if (!header_parsed) {
            headers = splitCsvLine(trimmed);
            col_ts = findColumnIndex(headers, {"timestamp", "datetime", "date_time", "time_stamp"});
            col_date = findColumnIndex(headers, {"date"});
            col_time = findColumnIndex(headers, {"time"});
            if (col_ts < 0 && col_date >= 0 && col_time < 0) {
    col_ts = col_date;
}
            if (col_ts < 0 && col_date < 0) {
                col_ts = findColumnIndex(headers, {"time"});
            }
            if (col_ts < 0 && col_date >= 0 && col_time < 0) {
             col_ts = col_date;
            }
            col_open = findColumnIndex(headers, {"open", "o"});
            col_high = findColumnIndex(headers, {"high", "h"});
            col_low = findColumnIndex(headers, {"low", "l"});
            col_close = findColumnIndex(headers, {"close", "c"});
            col_vol = findColumnIndex(headers, {"volume", "vol", "v"});

            if ((col_ts < 0 && (col_date < 0 || col_time < 0)) ||
                col_open < 0 || col_high < 0 || col_low < 0 || col_close < 0) {
                out_error = "CSV header missing required OHLC/timestamp columns in: " + path;
                return false;
            }
            header_parsed = true;
            continue;
        }

        ++out_report.total_rows;
        std::vector<std::string> cols = splitCsvLine(trimmed);
        size_t max_col = static_cast<size_t>(std::max(
            std::max(col_ts, std::max(col_date, col_time)),
            std::max(std::max(col_open, col_high), std::max(col_low, std::max(col_close, col_vol)))));

        if (cols.size() <= max_col) {
            ++out_report.invalid_rows;
            continue;
        }

        std::string ts_str = (col_ts >= 0) ? cols[static_cast<size_t>(col_ts)]
                                           : (cols[static_cast<size_t>(col_date)] + " " + cols[static_cast<size_t>(col_time)]);
        int64_t ts = 0;
        if (!TimeUtils::parseTimestampToEpoch(ts_str, ts, input_tz_offset_minutes)) {
            ++out_report.invalid_rows;
            continue;
        }

        if (convention == TimestampConvention::BAR_CLOSE) {
            ts -= tf_seconds;
        }

        Candle c;
        c.timestamp = ts;
        c.timeframe = timeframe;
        if (!parseDoubleStrict(cols[static_cast<size_t>(col_open)], c.open) ||
            !parseDoubleStrict(cols[static_cast<size_t>(col_high)], c.high) ||
            !parseDoubleStrict(cols[static_cast<size_t>(col_low)], c.low) ||
            !parseDoubleStrict(cols[static_cast<size_t>(col_close)], c.close)) {
            ++out_report.invalid_rows;
            continue;
        }

        if (col_vol >= 0 && !cols[static_cast<size_t>(col_vol)].empty()) {
            if (!parseDoubleStrict(cols[static_cast<size_t>(col_vol)], c.volume)) {
                ++out_report.invalid_rows;
                continue;
            }
        } else {
            c.volume = 0.0;
        }

        if (!c.isValid()) {
            ++out_report.invalid_rows;
            continue;
        }

        raw_candles.push_back(c);
    }

    if (!header_parsed) {
        out_error = "CSV file has no header or data: " + path;
        return false;
    }

    // Sort chronologically (stable sort preserves file order for duplicates before deduplication)
    std::stable_sort(raw_candles.begin(), raw_candles.end(),
                     [](const Candle& a, const Candle& b) {
                         return a.timestamp < b.timestamp;
                     });

    // Deduplicate timestamps
    for (size_t i = 0; i < raw_candles.size(); ++i) {
        if (!out_candles.empty() && out_candles.back().timestamp == raw_candles[i].timestamp) {
            ++out_report.duplicate_timestamps;
            out_report.duplicate_timestamp_list.push_back(raw_candles[i].timestamp);
            if (dup_policy == DuplicateTimestampPolicy::KEEP_LAST) {
                out_candles.back() = raw_candles[i];
            }
        } else {
            out_candles.push_back(raw_candles[i]);
        }
    }

    out_report.valid_candles = out_candles.size();
    out_report.missing_gaps = detectMissingCandles(
        out_candles, static_cast<int>(timeframe), session_start_minutes, session_end_minutes);
    for (size_t i = 0; i < out_report.missing_gaps.size(); ++i) {
        out_report.missing_candles_count += static_cast<size_t>(out_report.missing_gaps[i].missing_bars);
    }

    if (out_report.invalid_rows > 0) {
        out_report.warnings.push_back("Skipped invalid OHLC rows");
    }
    if (out_report.duplicate_timestamps > 0) {
        out_report.warnings.push_back("Detected and resolved duplicate timestamps");
    }
    if (out_report.missing_candles_count > 0) {
        out_report.warnings.push_back("Detected missing session candle(s)");
    }

    return true;
}

bool MarketDataLoader::loadOptionCandlesFromCsv(const std::string& path,
                                                TimestampConvention convention,
                                                DuplicateTimestampPolicy dup_policy,
                                                int input_tz_offset_minutes,
                                                std::vector<OptionCandle>& out_candles,
                                                DataLoadReport& out_report,
                                                std::string& out_error) {
    out_candles.clear();
    out_report = DataLoadReport();
    out_report.file_path = path;

    std::ifstream ifs(path.c_str(), std::ios::in);
    if (!ifs.is_open()) {
        out_error = "Unable to open options CSV file: " + path;
        return false;
    }

    std::string line;
    std::vector<std::string> headers;
    bool header_parsed = false;

    int col_ts = -1, col_symbol = -1, col_underlying = -1, col_expiry = -1;
    int col_strike = -1, col_type = -1;
    int col_open = -1, col_high = -1, col_low = -1, col_close = -1, col_vol = -1, col_oi = -1;

    std::vector<OptionCandle> raw_candles;

    while (std::getline(ifs, line)) {
        std::string trimmed = TimeUtils::trim(line);
        if (trimmed.empty()) continue;
        if (trimmed[0] == '#') {
            std::string lower_comment = toLowerTrim(trimmed);
            if (lower_comment.find("synthetic") != std::string::npos) {
                out_report.marked_synthetic = true;
            }
            continue;
        }

        if (!header_parsed) {
            headers = splitCsvLine(trimmed);
            col_ts = findColumnIndex(headers, {"timestamp", "datetime", "date_time"});
            col_symbol = findColumnIndex(headers, {"symbol", "option_symbol", "contract"});
            col_underlying = findColumnIndex(headers, {"underlying", "index"});
            col_expiry = findColumnIndex(headers, {"expiry", "expiry_date"});
            col_strike = findColumnIndex(headers, {"strike", "strike_price"});
            col_type = findColumnIndex(headers, {"option_type", "type", "ce_pe"});
            col_open = findColumnIndex(headers, {"open", "o"});
            col_high = findColumnIndex(headers, {"high", "h"});
            col_low = findColumnIndex(headers, {"low", "l"});
            col_close = findColumnIndex(headers, {"close", "c"});
            col_vol = findColumnIndex(headers, {"volume", "vol"});
            col_oi = findColumnIndex(headers, {"oi", "open_interest"});

            if (col_ts < 0 || col_symbol < 0 || col_strike < 0 || col_type < 0 ||
                col_open < 0 || col_high < 0 || col_low < 0 || col_close < 0) {
                out_error = "Options CSV header missing required columns in: " + path;
                return false;
            }
            header_parsed = true;
            continue;
        }

        ++out_report.total_rows;
        std::vector<std::string> cols = splitCsvLine(trimmed);
        size_t max_col = static_cast<size_t>(std::max(
            std::max(std::max(col_ts, col_symbol), std::max(col_strike, col_type)),
            std::max(std::max(col_open, col_high), std::max(col_low, col_close))));

        if (cols.size() <= max_col) {
            ++out_report.invalid_rows;
            continue;
        }

        OptionCandle oc;
        if (!TimeUtils::parseTimestampToEpoch(cols[static_cast<size_t>(col_ts)], oc.timestamp, input_tz_offset_minutes)) {
            ++out_report.invalid_rows;
            continue;
        }
        if (convention == TimestampConvention::BAR_CLOSE) {
            oc.timestamp -= 60LL;
        }

        oc.symbol = cols[static_cast<size_t>(col_symbol)];
        if (col_underlying >= 0 && static_cast<size_t>(col_underlying) < cols.size()) {
            oc.underlying = cols[static_cast<size_t>(col_underlying)];
        }
        if (col_expiry >= 0 && static_cast<size_t>(col_expiry) < cols.size()) {
            oc.expiry = cols[static_cast<size_t>(col_expiry)];
        }
        if (!parseDoubleStrict(cols[static_cast<size_t>(col_strike)], oc.strike)) {
            ++out_report.invalid_rows;
            continue;
        }
        oc.option_type = parseOptionTypeStr(cols[static_cast<size_t>(col_type)]);

        if (!parseDoubleStrict(cols[static_cast<size_t>(col_open)], oc.open) ||
            !parseDoubleStrict(cols[static_cast<size_t>(col_high)], oc.high) ||
            !parseDoubleStrict(cols[static_cast<size_t>(col_low)], oc.low) ||
            !parseDoubleStrict(cols[static_cast<size_t>(col_close)], oc.close)) {
            ++out_report.invalid_rows;
            continue;
        }

        if (col_vol >= 0 && static_cast<size_t>(col_vol) < cols.size() && !cols[static_cast<size_t>(col_vol)].empty()) {
            parseDoubleStrict(cols[static_cast<size_t>(col_vol)], oc.volume);
        }
        if (col_oi >= 0 && static_cast<size_t>(col_oi) < cols.size() && !cols[static_cast<size_t>(col_oi)].empty()) {
            parseDoubleStrict(cols[static_cast<size_t>(col_oi)], oc.open_interest);
        }

        if (!oc.isValid()) {
            ++out_report.invalid_rows;
            continue;
        }

        raw_candles.push_back(oc);
    }

    if (!header_parsed) {
        out_error = "Options CSV file has no header or data: " + path;
        return false;
    }

    std::stable_sort(raw_candles.begin(), raw_candles.end(),
                     [](const OptionCandle& a, const OptionCandle& b) {
                         if (a.timestamp != b.timestamp) return a.timestamp < b.timestamp;
                         return a.symbol < b.symbol;
                     });

    for (size_t i = 0; i < raw_candles.size(); ++i) {
        if (!out_candles.empty() &&
            out_candles.back().timestamp == raw_candles[i].timestamp &&
            out_candles.back().symbol == raw_candles[i].symbol) {
            ++out_report.duplicate_timestamps;
            out_report.duplicate_timestamp_list.push_back(raw_candles[i].timestamp);
            if (dup_policy == DuplicateTimestampPolicy::KEEP_LAST) {
                out_candles.back() = raw_candles[i];
            }
        } else {
            out_candles.push_back(raw_candles[i]);
        }
    }

    out_report.valid_candles = out_candles.size();
    return true;
}

std::vector<Candle> MarketDataLoader::aggregate1mTo15m(const std::vector<Candle>& candles_1m,
                                                       int session_start_minutes,
                                                       int session_end_minutes,
                                                       int or_minutes) {
    std::vector<Candle> result;
    if (candles_1m.empty() || or_minutes <= 0) return result;

    // Group bars strictly within each IST day and session bucket aligned to session_start_minutes.
    int current_day = -1;
    int current_bucket = -1;
    Candle agg;
    bool has_agg = false;

    for (size_t i = 0; i < candles_1m.size(); ++i) {
        const Candle& c = candles_1m[i];
        int min_of_day = TimeUtils::istMinutesOfDay(c.timestamp);
        if (min_of_day < session_start_minutes || min_of_day >= session_end_minutes) {
            continue;
        }
        int day_key = TimeUtils::istDateKey(c.timestamp);
        int bucket = (min_of_day - session_start_minutes) / or_minutes;

        if (!has_agg || day_key != current_day || bucket != current_bucket) {
            if (has_agg) {
                result.push_back(agg);
            }
            current_day = day_key;
            current_bucket = bucket;

            DateTimeIST dt = TimeUtils::epochToIst(c.timestamp);
            int bucket_start_min = session_start_minutes + bucket * or_minutes;
            dt.hour = bucket_start_min / 60;
            dt.minute = bucket_start_min % 60;
            dt.second = 0;

            agg.timestamp = TimeUtils::istToEpoch(dt);
            agg.open = c.open;
            agg.high = c.high;
            agg.low = c.low;
            agg.close = c.close;
            agg.volume = c.volume;
            agg.timeframe = Timeframe::M15;
            has_agg = true;
        } else {
            if (c.high > agg.high) agg.high = c.high;
            if (c.low < agg.low) agg.low = c.low;
            agg.close = c.close;
            agg.volume += c.volume;
        }
    }

    if (has_agg) {
        result.push_back(agg);
    }

    return result;
}

std::vector<MissingCandleGap> MarketDataLoader::detectMissingCandles(const std::vector<Candle>& candles,
                                                                     int timeframe_minutes,
                                                                     int session_start_minutes,
                                                                     int session_end_minutes) {
    std::vector<MissingCandleGap> gaps;
    if (candles.empty() || timeframe_minutes <= 0) return gaps;

    const int64_t step_sec = static_cast<int64_t>(timeframe_minutes) * 60LL;

    // Group by IST trading day and check expected grid from first to last session bar of that day
    std::map<int, std::vector<int64_t> > by_day;
    for (size_t i = 0; i < candles.size(); ++i) {
        int m = TimeUtils::istMinutesOfDay(candles[i].timestamp);
        if (m >= session_start_minutes && m < session_end_minutes) {
            by_day[TimeUtils::istDateKey(candles[i].timestamp)].push_back(candles[i].timestamp);
        }
    }

    for (std::map<int, std::vector<int64_t> >::const_iterator it = by_day.begin(); it != by_day.end(); ++it) {
        const std::vector<int64_t>& ts_list = it->second;
        if (ts_list.empty()) continue;

        DateTimeIST first_dt = TimeUtils::epochToIst(ts_list.front());
        first_dt.hour = session_start_minutes / 60;
        first_dt.minute = session_start_minutes % 60;
        first_dt.second = 0;
        int64_t expected_start = TimeUtils::istToEpoch(first_dt);

        if (ts_list.front() > expected_start) {
            int missing = static_cast<int>((ts_list.front() - expected_start) / step_sec);
            if (missing > 0) {
                MissingCandleGap gap;
                gap.expected_timestamp = expected_start;
                gap.missing_bars = missing;
                gap.session_date = TimeUtils::formatIstDate(expected_start);
                gaps.push_back(gap);
            }
        }

        for (size_t i = 1; i < ts_list.size(); ++i) {
            int64_t diff = ts_list[i] - ts_list[i - 1];
            if (diff > step_sec) {
                int missing = static_cast<int>(diff / step_sec) - 1;
                if (missing > 0) {
                    MissingCandleGap gap;
                    gap.expected_timestamp = ts_list[i - 1] + step_sec;
                    gap.missing_bars = missing;
                    gap.session_date = TimeUtils::formatIstDate(gap.expected_timestamp);
                    gaps.push_back(gap);
                }
            }
        }
    }

    return gaps;
}

bool MarketDataLoader::loadInstrumentData(const InstrumentConfig& inst,
                                          const StrategyConfig& cfg,
                                          MarketDataSet& out_dataset,
                                          std::string& out_error) {
    out_dataset = MarketDataSet();
    out_dataset.instrument = inst;

    int start_m = 555, end_m = 930;
    TimeUtils::parseHHMM(cfg.session_start, start_m);
    TimeUtils::parseHHMM(cfg.session_end, end_m);

    if (!loadCandlesFromCsv(inst.data_1m_path,
                            Timeframe::M1,
                            cfg.timestamp_convention,
                            cfg.duplicate_timestamp_policy,
                            cfg.input_tz_offset_minutes,
                            start_m,
                            end_m,
                            out_dataset.candles_1m,
                            out_dataset.report_1m,
                            out_error)) {
        return false;
    }

    if (!inst.data_15m_path.empty()) {
        std::string err15;
        if (loadCandlesFromCsv(inst.data_15m_path,
                               Timeframe::M15,
                               cfg.timestamp_convention,
                               cfg.duplicate_timestamp_policy,
                               cfg.input_tz_offset_minutes,
                               start_m,
                               end_m,
                               out_dataset.candles_15m,
                               out_dataset.report_15m,
                               err15)) {
            // Loaded 15m directly from CSV
        } else {
            // Fall back to aggregating 1m -> 15m if optional 15m file not present
            out_dataset.candles_15m = aggregate1mTo15m(
                out_dataset.candles_1m, start_m, end_m, cfg.opening_range_minutes);
            out_dataset.report_15m.warnings.push_back(
                "15m CSV not loaded (" + err15 + "); aggregated from 1m candles.");
        }
    } else {
        out_dataset.candles_15m = aggregate1mTo15m(
            out_dataset.candles_1m, start_m, end_m, cfg.opening_range_minutes);
    }

    if (!inst.options_data_path.empty()) {
        std::string opt_err;
        if (loadOptionCandlesFromCsv(inst.options_data_path,
                                     cfg.timestamp_convention,
                                     cfg.duplicate_timestamp_policy,
                                     cfg.input_tz_offset_minutes,
                                     out_dataset.option_candles,
                                     out_dataset.report_options,
                                     opt_err)) {
            out_dataset.has_options_data = !out_dataset.option_candles.empty();
        } else {
            out_dataset.has_options_data = false;
            out_dataset.report_options.warnings.push_back(
                "Historical options CSV unavailable (" + opt_err + "); falling back to SIGNAL-ONLY index backtest.");
        }
    }

    out_dataset.is_synthetic = inst.is_synthetic_data ||
                               out_dataset.report_1m.marked_synthetic ||
                               out_dataset.report_15m.marked_synthetic ||
                               out_dataset.report_options.marked_synthetic;

    return !out_dataset.candles_1m.empty();
}

} // namespace trading
