#ifndef TRADING_TIME_UTILS_H
#define TRADING_TIME_UTILS_H

#include <cstdint>
#include <string>

namespace trading {

struct DateTimeIST {
    int year = 1970;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

class TimeUtils {
public:
    static constexpr int IST_OFFSET_SECONDS = 5 * 3600 + 30 * 60; // +05:30

    // Converts civil date-time in IST to UTC epoch seconds.
    static int64_t istToEpoch(const DateTimeIST& dt);

    // Converts UTC epoch seconds to civil date-time in IST.
    static DateTimeIST epochToIst(int64_t epoch_seconds);

    // Parses timestamp strings such as:
    //   "2025-01-15 09:15:00"
    //   "2025-01-15 09:15"
    //   "2025-01-15T09:15:00+05:30"
    //   "2025-01-15T03:45:00Z"
    // Returns true on success and writes UTC epoch seconds.
    static bool parseTimestampToEpoch(const std::string& text,
                                      int64_t& out_epoch,
                                      int default_offset_minutes = 330);

    // Parses "HH:MM" or "HH:MM:SS" into minutes from midnight [0, 1439].
    static bool parseHHMM(const std::string& text, int& out_minutes);

    // Formatting helpers (always in Asia/Kolkata / IST).
    static std::string formatIstDateTime(int64_t epoch_seconds);
    static std::string formatIstDate(int64_t epoch_seconds);
    static std::string formatIstMonth(int64_t epoch_seconds);
    static std::string formatIstTime(int64_t epoch_seconds);

    // Minutes since IST midnight (0..1439).
    static int istMinutesOfDay(int64_t epoch_seconds);

    // Day key (YYYYMMDD integer) in IST for fast session comparison.
    static int istDateKey(int64_t epoch_seconds);

    // Creates directory tree if missing; returns true if exists or created.
    static bool ensureDirectory(const std::string& path);

    // Trims leading and trailing whitespace.
    static std::string trim(const std::string& s);
};

} // namespace trading

#endif // TRADING_TIME_UTILS_H
