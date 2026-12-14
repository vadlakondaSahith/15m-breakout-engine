#include "Logger.h"
#include "TimeUtils.h"

#include <iostream>

namespace trading {

Logger::Logger() : min_level_(LogLevel::INFO), console_enabled_(true) {}

Logger::~Logger() {
    if (file_.is_open()) {
        file_.close();
    }
}

void Logger::setMinLevel(LogLevel level) {
    min_level_ = level;
}

void Logger::setConsoleEnabled(bool enabled) {
    console_enabled_ = enabled;
}

bool Logger::setLogFile(const std::string& path) {
    if (file_.is_open()) {
        file_.close();
    }
    size_t slash = path.find_last_of("/\\");
    if (slash != std::string::npos) {
        TimeUtils::ensureDirectory(path.substr(0, slash));
    }
    file_.open(path.c_str(), std::ios::out | std::ios::trunc);
    return file_.is_open();
}

const char* Logger::levelToString(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG: return "DEBUG";
        case LogLevel::INFO:  return "INFO";
        case LogLevel::WARN:  return "WARN";
        case LogLevel::ERROR: return "ERROR";
    }
    return "INFO";
}

void Logger::log(LogLevel level, const std::string& component, const std::string& message) {
    if (static_cast<int>(level) < static_cast<int>(min_level_)) {
        return;
    }
    std::string line = "[" + std::string(levelToString(level)) + "] [" + component + "] " + message;
    entries_.push_back(line);

    if (console_enabled_) {
        if (level == LogLevel::ERROR) {
            std::cerr << line << "\n";
        } else {
            std::cout << line << "\n";
        }
    }
    if (file_.is_open()) {
        file_ << line << "\n";
        file_.flush();
    }
}

void Logger::debug(const std::string& component, const std::string& message) {
    log(LogLevel::DEBUG, component, message);
}

void Logger::info(const std::string& component, const std::string& message) {
    log(LogLevel::INFO, component, message);
}

void Logger::warn(const std::string& component, const std::string& message) {
    log(LogLevel::WARN, component, message);
}

void Logger::error(const std::string& component, const std::string& message) {
    log(LogLevel::ERROR, component, message);
}

} // namespace trading
