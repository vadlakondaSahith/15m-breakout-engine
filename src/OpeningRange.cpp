#include "OpeningRange.h"
#include "TimeUtils.h"

namespace trading {

OpeningRangeTracker::OpeningRangeTracker(int session_start_minutes, int or_minutes)
    : session_start_minutes_(session_start_minutes),
      or_minutes_(or_minutes),
      or_end_epoch_(0) {}

void OpeningRangeTracker::resetForSession(int session_date_key, int64_t session_start_epoch) {
    data_ = OpeningRangeData();
    data_.session_date_key = session_date_key;
    data_.start_timestamp = session_start_epoch;
    or_end_epoch_ = session_start_epoch + static_cast<int64_t>(or_minutes_) * 60LL;
}

void OpeningRangeTracker::on1mCandle(const Candle& candle) {
    if (data_.established) return;

    int day_key = TimeUtils::istDateKey(candle.timestamp);
    if (data_.session_date_key != day_key) {
        DateTimeIST dt = TimeUtils::epochToIst(candle.timestamp);
        dt.hour = session_start_minutes_ / 60;
        dt.minute = session_start_minutes_ % 60;
        dt.second = 0;
        resetForSession(day_key, TimeUtils::istToEpoch(dt));
    }

    if (candle.timestamp < data_.start_timestamp) {
        return;
    }

    if (candle.timestamp < or_end_epoch_) {
        if (data_.bars_collected == 0) {
            data_.or_open = candle.open;
            data_.orh = candle.high;
            data_.orl = candle.low;
        } else {
            if (candle.high > data_.orh) data_.orh = candle.high;
            if (candle.low < data_.orl) data_.orl = candle.low;
        }
        data_.or_close = candle.close;
        ++data_.bars_collected;

        // If this 1m candle ends exactly at or_end_epoch_ (e.g., 09:29 closing at 09:30), OR is complete.
        if (candle.closeTimestamp() >= or_end_epoch_) {
            data_.established = true;
            data_.completion_timestamp = or_end_epoch_;
        }
    } else if (data_.bars_collected > 0) {
        // First post-OR candle arrived after a missing final OR minute bar: finalize OR now.
        data_.established = true;
        data_.completion_timestamp = or_end_epoch_;
    }
}

void OpeningRangeTracker::onCompleted15mCandle(const Candle& candle_15m) {
    if (data_.established) return;
    int mod = TimeUtils::istMinutesOfDay(candle_15m.timestamp);
    if (mod != session_start_minutes_) return;

    data_.session_date_key = TimeUtils::istDateKey(candle_15m.timestamp);
    data_.start_timestamp = candle_15m.timestamp;
    data_.completion_timestamp = candle_15m.timestamp + static_cast<int64_t>(or_minutes_) * 60LL;
    or_end_epoch_ = data_.completion_timestamp;
    data_.or_open = candle_15m.open;
    data_.orh = candle_15m.high;
    data_.orl = candle_15m.low;
    data_.or_close = candle_15m.close;
    data_.bars_collected = or_minutes_;
    data_.established = true;
}

} // namespace trading
