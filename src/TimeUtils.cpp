#include "TimeUtils.h"

#include <cctype>
#include <cstdio>
#include <sstream>

#ifdef _WIN32
#include <direct.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

namespace trading {

namespace {

// Howard Hinnant's civil calendar algorithms (exact, timezone-independent).
int64_t daysFromCivil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civilFromDays(int64_t z, int& y, int& m, int& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t y_base = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned day = doy - (153 * mp + 2) / 5 + 1;
    const unsigned month = mp + (mp < 10 ? 3 : -9);
    y = static_cast<int>(y_base + (month <= 2));
    m = static_cast<int>(month);
    d = static_cast<int>(day);
}

bool isLeapYear(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

int daysInMonth(int y, int m) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1 || m > 12) return 0;
    if (m == 2 && isLeapYear(y)) return 29;
    return days[m - 1];
}

bool parseTwoDigits(const std::string& s, size_t pos, int& out) {
    if (pos + 2 > s.size()) return false;
    if (!std::isdigit(static_cast<unsigned char>(s[pos])) ||
        !std::isdigit(static_cast<unsigned char>(s[pos + 1]))) {
        return false;
    }
    out = (s[pos] - '0') * 10 + (s[pos + 1] - '0');
    return true;
}

bool parseFourDigits(const std::string& s, size_t pos, int& out) {
    if (pos + 4 > s.size()) return false;
    for (size_t i = 0; i < 4; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[pos + i]))) return false;
    }
    out = (s[pos] - '0') * 1000 + (s[pos + 1] - '0') * 100 +
          (s[pos + 2] - '0') * 10 + (s[pos + 3] - '0');
    return true;
}

} // namespace

std::string TimeUtils::trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

int64_t TimeUtils::istToEpoch(const DateTimeIST& dt) {
    int64_t days = daysFromCivil(dt.year, static_cast<unsigned>(dt.month), static_cast<unsigned>(dt.day));
    int64_t local_sec = days * 86400LL + dt.hour * 3600LL + dt.minute * 60LL + dt.second;
    return local_sec - IST_OFFSET_SECONDS;
}

DateTimeIST TimeUtils::epochToIst(int64_t epoch_seconds) {
    int64_t local_sec = epoch_seconds + IST_OFFSET_SECONDS;
    int64_t days = local_sec >= 0 ? (local_sec / 86400LL) : ((local_sec - 86399LL) / 86400LL);
    int64_t rem = local_sec - days * 86400LL;

    DateTimeIST dt;
    civilFromDays(days, dt.year, dt.month, dt.day);
    dt.hour = static_cast<int>(rem / 3600LL);
    rem %= 3600LL;
    dt.minute = static_cast<int>(rem / 60LL);
    dt.second = static_cast<int>(rem % 60LL);
    return dt;
}

bool TimeUtils::parseTimestampToEpoch(const std::string& text,
                                      int64_t& out_epoch,
                                      int default_offset_minutes) {
    std::string s = trim(text);
    if (s.size() < 16) return false;

    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
    if (!parseFourDigits(s, 0, year)) return false;
    if (s[4] != '-' && s[4] != '/') return false;
    if (!parseTwoDigits(s, 5, month)) return false;
    if (s[7] != '-' && s[7] != '/') return false;
    if (!parseTwoDigits(s, 8, day)) return false;
    if (s[10] != ' ' && s[10] != 'T' && s[10] != 't') return false;
    if (!parseTwoDigits(s, 11, hour)) return false;
    if (s[13] != ':') return false;
    if (!parseTwoDigits(s, 14, minute)) return false;

    size_t pos = 16;
    if (pos < s.size() && s[pos] == ':') {
        if (!parseTwoDigits(s, pos + 1, second)) return false;
        pos += 3;
    }

    if (month < 1 || month > 12) return false;
    if (day < 1 || day > daysInMonth(year, month)) return false;
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) return false;

    // Optional fractional seconds (e.g. .000)
    if (pos < s.size() && s[pos] == '.') {
        ++pos;
        while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
            ++pos;
        }
    }

    int offset_minutes = default_offset_minutes;
    if (pos < s.size()) {
        if (s[pos] == 'Z' || s[pos] == 'z') {
            offset_minutes = 0;
            ++pos;
        } else if (s[pos] == '+' || s[pos] == '-') {
            int sign = (s[pos] == '+') ? 1 : -1;
            ++pos;
            int oh = 0, om = 0;
            if (!parseTwoDigits(s, pos, oh)) return false;
            pos += 2;
            if (pos < s.size() && s[pos] == ':') ++pos;
            if (pos + 2 <= s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
                if (!parseTwoDigits(s, pos, om)) return false;
                pos += 2;
            }
            if (oh > 14 || om > 59) return false;
            offset_minutes = sign * (oh * 60 + om);
        } else {
            return false;
        }
    }

    if (pos != s.size()) return false;

    int64_t days = daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
    int64_t local_sec = days * 86400LL + hour * 3600LL + minute * 60LL + second;
    out_epoch = local_sec - static_cast<int64_t>(offset_minutes) * 60LL;
    return true;
}

bool TimeUtils::parseHHMM(const std::string& text, int& out_minutes) {
    std::string s = trim(text);
    if (s.size() < 5) return false;
    int h = 0, m = 0;
    if (!parseTwoDigits(s, 0, h) || s[2] != ':' || !parseTwoDigits(s, 3, m)) {
        return false;
    }
    if (h < 0 || h > 23 || m < 0 || m > 59) return false;
    out_minutes = h * 60 + m;
    return true;
}

std::string TimeUtils::formatIstDateTime(int64_t epoch_seconds) {
    DateTimeIST dt = epochToIst(epoch_seconds);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                  dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    return std::string(buf);
}

std::string TimeUtils::formatIstDate(int64_t epoch_seconds) {
    DateTimeIST dt = epochToIst(epoch_seconds);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", dt.year, dt.month, dt.day);
    return std::string(buf);
}

std::string TimeUtils::formatIstMonth(int64_t epoch_seconds) {
    DateTimeIST dt = epochToIst(epoch_seconds);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02d", dt.year, dt.month);
    return std::string(buf);
}

std::string TimeUtils::formatIstTime(int64_t epoch_seconds) {
    DateTimeIST dt = epochToIst(epoch_seconds);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", dt.hour, dt.minute, dt.second);
    return std::string(buf);
}

int TimeUtils::istMinutesOfDay(int64_t epoch_seconds) {
    DateTimeIST dt = epochToIst(epoch_seconds);
    return dt.hour * 60 + dt.minute;
}

int TimeUtils::istDateKey(int64_t epoch_seconds) {
    DateTimeIST dt = epochToIst(epoch_seconds);
    return dt.year * 10000 + dt.month * 100 + dt.day;
}

bool TimeUtils::ensureDirectory(const std::string& path) {
    if (path.empty()) return false;
    std::string normalized = path;
    for (size_t i = 0; i < normalized.size(); ++i) {
        if (normalized[i] == '\\') normalized[i] = '/';
    }

    std::string current;
    for (size_t i = 0; i < normalized.size(); ++i) {
        current.push_back(normalized[i]);
        bool at_sep = (normalized[i] == '/' || i + 1 == normalized.size());
        if (!at_sep) continue;

        std::string check = current;
        if (check.size() > 1 && check.back() == '/') check.pop_back();
        // Skip drive root like "C:" or "/"
        if (check.empty() || (check.size() == 2 && check[1] == ':')) continue;

#ifdef _WIN32
        struct _stat st;
        if (_stat(check.c_str(), &st) != 0) {
            if (_mkdir(check.c_str()) != 0) {
                return false;
            }
        }
#else
        struct stat st;
        if (stat(check.c_str(), &st) != 0) {
            if (mkdir(check.c_str(), 0755) != 0) {
                return false;
            }
        }
#endif
    }
    return true;
}

} // namespace trading
