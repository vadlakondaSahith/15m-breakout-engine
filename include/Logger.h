#ifndef TRADING_LOGGER_H
#define TRADING_LOGGER_H

#include <fstream>
#include <string>
#include <vector>

namespace trading {

enum class LogLevel {
    DEBUG = 0,
    INFO = 1,
    WARN = 2,
    ERROR = 3
};

class Logger {
public:
    Logger();
    ~Logger();

    void setMinLevel(LogLevel level);
    void setConsoleEnabled(bool enabled);
    bool setLogFile(const std::string& path);

    void log(LogLevel level, const std::string& component, const std::string& message);
    void debug(const std::string& component, const std::string& message);
    void info(const std::string& component, const std::string& message);
    void warn(const std::string& component, const std::string& message);
    void error(const std::string& component, const std::string& message);

    const std::vector<std::string>& entries() const { return entries_; }
    void clearEntries() { entries_.clear(); }

private:
    LogLevel min_level_;
    bool console_enabled_;
    std::ofstream file_;
    std::vector<std::string> entries_;

    static const char* levelToString(LogLevel level);
};

} // namespace trading

#endif // TRADING_LOGGER_H
