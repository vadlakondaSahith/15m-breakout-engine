#ifndef TRADING_CANDLE_H
#define TRADING_CANDLE_H

#include <cmath>
#include <cstdint>
#include <string>

namespace trading {

enum class Timeframe {
    M1 = 1,
    M15 = 15
};

enum class OptionType {
    NONE = 0,
    CE = 1,
    PE = 2
};

inline std::string optionTypeToString(OptionType type) {
    switch (type) {
        case OptionType::CE: return "CE";
        case OptionType::PE: return "PE";
        default: return "NONE";
    }
}

struct Candle {
    int64_t timestamp = 0; // Bar open timestamp in UTC epoch seconds (displayed in IST)
    double open = 0.0;
    double high = 0.0;
    double low = 0.0;
    double close = 0.0;
    double volume = 0.0;
    Timeframe timeframe = Timeframe::M1;

    bool isBullish() const { return close > open; }
    bool isBearish() const { return close < open; }
    bool isDoji(double eps = 1e-9) const { return std::fabs(close - open) <= eps; }

    double bodyHigh() const { return open > close ? open : close; }
    double bodyLow() const { return open < close ? open : close; }

    int64_t closeTimestamp() const {
        return timestamp + static_cast<int64_t>(timeframe) * 60LL;
    }

    bool isValid() const {
        if (timestamp <= 0) return false;
        if (!std::isfinite(open) || !std::isfinite(high) ||
            !std::isfinite(low) || !std::isfinite(close) || !std::isfinite(volume)) {
            return false;
        }
        if (open <= 0.0 || high <= 0.0 || low <= 0.0 || close <= 0.0 || volume < 0.0) {
            return false;
        }
        if (high < low) return false;
        if (high < open || high < close) return false;
        if (low > open || low > close) return false;
        return true;
    }
};

struct OptionCandle {
    int64_t timestamp = 0;
    std::string symbol;
    std::string underlying;
    std::string expiry; // YYYY-MM-DD
    double strike = 0.0;
    OptionType option_type = OptionType::NONE;
    double open = 0.0;
    double high = 0.0;
    double low = 0.0;
    double close = 0.0;
    double volume = 0.0;
    double open_interest = 0.0;

    bool isValid() const {
        if (timestamp <= 0 || symbol.empty() || option_type == OptionType::NONE) return false;
        if (!std::isfinite(open) || !std::isfinite(high) ||
            !std::isfinite(low) || !std::isfinite(close)) {
            return false;
        }
        if (open < 0.0 || high < 0.0 || low < 0.0 || close < 0.0) return false;
        if (high < low || high < open || high < close || low > open || low > close) return false;
        return true;
    }
};

} // namespace trading

#endif // TRADING_CANDLE_H
