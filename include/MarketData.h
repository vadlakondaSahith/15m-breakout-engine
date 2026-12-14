#ifndef TRADING_MARKET_DATA_H
#define TRADING_MARKET_DATA_H

#include "Candle.h"
#include "Config.h"
#include <string>
#include <vector>

namespace trading {

struct MissingCandleGap {
    int64_t expected_timestamp = 0;
    int missing_bars = 0;
    std::string session_date;
};

struct DataLoadReport {
    std::string file_path;
    size_t total_rows = 0;
    size_t valid_candles = 0;
    size_t invalid_rows = 0;
    size_t duplicate_timestamps = 0;
    size_t missing_candles_count = 0;
    bool marked_synthetic = false;
    std::vector<int64_t> duplicate_timestamp_list;
    std::vector<MissingCandleGap> missing_gaps;
    std::vector<std::string> warnings;
};

struct MarketDataSet {
    InstrumentConfig instrument;
    std::vector<Candle> candles_1m;
    std::vector<Candle> candles_15m;
    std::vector<OptionCandle> option_candles;
    DataLoadReport report_1m;
    DataLoadReport report_15m;
    DataLoadReport report_options;
    bool has_options_data = false;
    bool is_synthetic = false;
};

class MarketDataLoader {
public:
    static bool loadCandlesFromCsv(const std::string& path,
                                   Timeframe timeframe,
                                   TimestampConvention convention,
                                   DuplicateTimestampPolicy dup_policy,
                                   int input_tz_offset_minutes,
                                   int session_start_minutes,
                                   int session_end_minutes,
                                   std::vector<Candle>& out_candles,
                                   DataLoadReport& out_report,
                                   std::string& out_error);

    static bool loadOptionCandlesFromCsv(const std::string& path,
                                         TimestampConvention convention,
                                         DuplicateTimestampPolicy dup_policy,
                                         int input_tz_offset_minutes,
                                         std::vector<OptionCandle>& out_candles,
                                         DataLoadReport& out_report,
                                         std::string& out_error);

    // Aggregates 1-minute candles into 15-minute candles aligned to session_start_minutes.
    static std::vector<Candle> aggregate1mTo15m(const std::vector<Candle>& candles_1m,
                                                 int session_start_minutes,
                                                 int session_end_minutes,
                                                 int or_minutes = 15);

    // Detects missing bars within each trading day's active session window.
    static std::vector<MissingCandleGap> detectMissingCandles(const std::vector<Candle>& candles,
                                                              int timeframe_minutes,
                                                              int session_start_minutes,
                                                              int session_end_minutes);

    // Loads full dataset for an instrument according to StrategyConfig.
    static bool loadInstrumentData(const InstrumentConfig& inst,
                                   const StrategyConfig& cfg,
                                   MarketDataSet& out_dataset,
                                   std::string& out_error);
};

} // namespace trading

#endif // TRADING_MARKET_DATA_H
