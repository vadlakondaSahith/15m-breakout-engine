#ifndef TRADING_OPENING_RANGE_H
#define TRADING_OPENING_RANGE_H

#include "Candle.h"
#include <cstdint>

namespace trading {

struct OpeningRangeData {
    int session_date_key = 0; // YYYYMMDD in IST
    double orh = 0.0;
    double orl = 0.0;
    double or_open = 0.0;
    double or_close = 0.0;
    int64_t start_timestamp = 0;
    int64_t completion_timestamp = 0;
    int bars_collected = 0;
    bool established = false;

    double rangeWidth() const { return established ? (orh - orl) : 0.0; }
};

class OpeningRangeTracker {
public:
    OpeningRangeTracker(int session_start_minutes = 555, int or_minutes = 15);

    void resetForSession(int session_date_key, int64_t session_start_epoch);

    // Feed 1-minute candles chronologically during the session.
    // Marks established=true only once the 15m opening-range window completes.
    void on1mCandle(const Candle& candle);

    // Alternatively establish directly from a completed 15m opening-range candle.
    void onCompleted15mCandle(const Candle& candle_15m);

    bool isEstablished() const { return data_.established; }
    const OpeningRangeData& data() const { return data_; }

private:
    int session_start_minutes_;
    int or_minutes_;
    int64_t or_end_epoch_;
    OpeningRangeData data_;
};

} // namespace trading

#endif // TRADING_OPENING_RANGE_H
