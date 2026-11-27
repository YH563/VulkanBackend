#include "utils/logger.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <ostream>
#include <string>

namespace vulkan_backend::utils {

    namespace {

        std::string_view file_basename(std::string_view path) noexcept
        {
            const std::size_t slash = path.find_last_of("/\\");
            return slash == std::string_view::npos ? path : path.substr(slash + 1);
        }

        bool equals_ignore_case(std::string_view left, std::string_view right) noexcept
        {
            if (left.size() != right.size()) {
                return false;
            }
            return std::equal(left.begin(), left.end(), right.begin(), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) ==
                       std::tolower(static_cast<unsigned char>(b));
            });
        }

    } // namespace

    const char* log_level_name(LogLevel level) noexcept
    {
        switch (level) {
            case LogLevel::Trace:
                return "trace";
            case LogLevel::Debug:
                return "debug";
            case LogLevel::Info:
                return "info";
            case LogLevel::Warning:
                return "warn";
            case LogLevel::Error:
                return "error";
            case LogLevel::Critical:
                return "critical";
            case LogLevel::Off:
                return "off";
        }
        return "unknown";
    }

    std::optional<LogLevel> log_level_from_string(std::string_view name) noexcept
    {
        using Level = LogLevel;
        const std::pair<std::string_view, Level> table[] = {
            {"trace", Level::Trace},       {"debug", Level::Debug},     {"info", Level::Info},
            {"warn", Level::Warning},      {"warning", Level::Warning}, {"error", Level::Error},
            {"critical", Level::Critical}, {"off", Level::Off},
        };

        for (const auto& [text, level] : table) {
            if (equals_ignore_case(name, text)) {
                return level;
            }
        }
        return std::nullopt;
    }

    ConsoleSink::ConsoleSink() : out_(&std::cout), err_(&std::cerr) {}

    ConsoleSink::ConsoleSink(std::ostream& out, std::ostream& err) : out_(&out), err_(&err) {}

    void ConsoleSink::write(const LogRecord& record)
    {
        // 严重到需要打断阅读的日志走 stderr，避免被 stdout 重定向吞掉。
        std::ostream& out = record.level >= LogLevel::Warning ? *err_ : *out_;

        const std::time_t seconds = std::chrono::system_clock::to_time_t(record.timestamp);
        std::tm local{};
#if defined(_WIN32)
        localtime_s(&local, &seconds);
#else
        localtime_r(&seconds, &local);
#endif
        const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
                                record.timestamp.time_since_epoch()) %
                            1000;

        std::lock_guard<std::mutex> lock(mutex_);
        out << std::put_time(&local, "%Y-%m-%d %H:%M:%S") << '.' << std::setfill('0')
            << std::setw(3) << millis.count() << std::setfill(' ') << " [" << std::left
            << log_level_name(record.level) << std::right << "] [" << record.category << "] "
            << record.message;

        if (record.location.line != 0) {
            out << " (" << file_basename(record.location.file) << ':' << record.location.line
                << ')';
        }
        out << '\n';
    }

    void ConsoleSink::flush()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        out_->flush();
        err_->flush();
    }

    Logger& Logger::instance()
    {
        static Logger logger;
        return logger;
    }

    Logger::Logger() { sinks_.push_back(std::make_shared<ConsoleSink>()); }

    void Logger::set_min_level(LogLevel level) noexcept
    {
        min_level_.store(level, std::memory_order_relaxed);
    }

    LogLevel Logger::min_level() const noexcept
    {
        return min_level_.load(std::memory_order_relaxed);
    }

    bool Logger::enabled(LogLevel level) const noexcept
    {
        const LogLevel minimum = min_level();
        return minimum != LogLevel::Off && level >= minimum && level != LogLevel::Off;
    }

    void Logger::add_sink(std::shared_ptr<LogSink> sink)
    {
        if (!sink) {
            return;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        sinks_.push_back(std::move(sink));
    }

    void Logger::clear_sinks()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sinks_.clear();
    }

    void Logger::log(LogLevel level, std::string_view category, std::string_view message,
                     SourceLocation location)
    {
        if (!enabled(level)) {
            return;
        }

        const LogRecord record{level,
                               category,
                               message,
                               std::chrono::system_clock::now(),
                               std::this_thread::get_id(),
                               location};

        // 错误日志立即落盘，避免程序在异常路径上退出时丢掉最后几行。
        const bool flush_after = level >= LogLevel::Error;

        std::lock_guard<std::mutex> lock(mutex_);
        for (const std::shared_ptr<LogSink>& sink : sinks_) {
            sink->write(record);
            if (flush_after) {
                sink->flush();
            }
        }
    }

    void Logger::flush()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const std::shared_ptr<LogSink>& sink : sinks_) {
            sink->flush();
        }
    }

    namespace detail {

        LogMessage::LogMessage(LogLevel level, std::string_view category, SourceLocation location)
            : level_(level), category_(category), location_(location),
              enabled_(Logger::instance().enabled(level))
        {
        }

        LogMessage::~LogMessage()
        {
            if (!enabled_) {
                return;
            }
            // stream_.str() 返回临时 string，先存下来，保证 log() 期间 string_view 有效。
            const std::string message = stream_.str();
            Logger::instance().log(level_, category_, message, location_);
        }

    } // namespace detail

} // namespace vulkan_backend::utils
