#pragma once

#include <string>
#include <fstream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace Engine {

enum class LogLevel { DEBUG, INFO, WARN, ERROR };

class Logger {
public:
    static Logger& instance();

    void setLevel(LogLevel level) { minLevel_ = level; }
    void setFile(const std::string& path);

    void log(LogLevel level, const std::string& msg);

    void debug(const std::string& m) { log(LogLevel::DEBUG, m); }
    void info (const std::string& m) { log(LogLevel::INFO,  m); }
    void warn (const std::string& m) { log(LogLevel::WARN,  m); }
    void error(const std::string& m) { log(LogLevel::ERROR, m); }

private:
    Logger() : minLevel_(LogLevel::INFO) {}
    Logger(const Logger&) = delete;

    std::mutex    mutex_;
    LogLevel      minLevel_;
    std::ofstream fileStream_;

    std::string levelStr(LogLevel l);
    std::string timestamp();
};

// Convenience macros
#define LOG_INFO(msg)  Engine::Logger::instance().info(msg)
#define LOG_WARN(msg)  Engine::Logger::instance().warn(msg)
#define LOG_ERROR(msg) Engine::Logger::instance().error(msg)
#define LOG_DEBUG(msg) Engine::Logger::instance().debug(msg)

} // namespace Engine
