#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string_view>
#include <thread>
#include <vector>

namespace vulkan_backend::utils {

    /**
     * @brief 日志级别，数值越大越严重。
     *
     * 过滤规则是“抬高地平线”：设置的最低级别以下的记录会被直接丢弃。
     * Off 表示彻底关闭日志。
     */
    enum class LogLevel : std::int32_t
    {
        Trace = 0,
        Debug = 1,
        Info = 2,
        Warning = 3,
        Error = 4,
        Critical = 5,
        Off = 6,
    };

    /**
     * @brief 调用点位置。
     *
     * 不用 std::source_location 是为了兼容 clangd 14：它依赖的 libstdc++ 版本
     * 在该编译器下不可用。__FILE__ / __LINE__ 由 VKB_LOG_* 宏在调用处展开，
     * GCC 和 Clang 都能正确捕获。
     */
    struct SourceLocation
    {
        /// 源文件路径，通常是 __FILE__。
        const char* file = "";

        /// 行号，通常是 __LINE__。
        std::uint32_t line = 0;
    };

    /**
     * @brief 返回级别的可读名称（小写）。
     *
     * @param level 日志级别。
     * @return 指向静态字符串的名称；未知值返回 "unknown"。
     */
    [[nodiscard]] const char* log_level_name(LogLevel level) noexcept;

    /**
     * @brief 把 "info"、"WARN" 之类的文本解析为级别（大小写不敏感）。
     *
     * @param name 文本名称，例如命令行参数。
     * @return 解析成功时返回级别；无法识别时返回 std::nullopt。
     */
    [[nodiscard]] std::optional<LogLevel> log_level_from_string(std::string_view name) noexcept;

    /**
     * @brief 一条日志记录，按值传给 Sink。
     *
     * category 与 message 都是 string_view：它们只在写入调用期间有效，
     * Sink 不能把它们保存下来。其余字段都是值，可以安全复制。
     */
    struct LogRecord
    {
        /// 日志级别。
        LogLevel level = LogLevel::Info;

        /// 日志类别，例如 "gpu"、"app"。
        std::string_view category;

        /// 已格式化的消息，UTF-8。
        std::string_view message;

        /// 日志产生的系统时间点。
        std::chrono::system_clock::time_point timestamp;

        /// 产生日志的线程。
        std::thread::id thread;

        /// 调用点位置。
        SourceLocation location;
    };

    /**
     * @brief 日志输出目标。
     *
     * 一个 Logger 可以挂多个 Sink（控制台、文件、测试缓冲），
     * 新增输出方式时只需要实现这个接口，不用改调用点。
     */
    class LogSink
    {
    public:
        virtual ~LogSink() = default;

        /**
         * @brief 写出一条日志。
         *
         * @param record 仅在本次调用期间有效，不得保存其中的 string_view。
         */
        virtual void write(const LogRecord& record) = 0;

        /**
         * @brief 刷新内部缓存；默认无操作。
         */
        virtual void flush() {}
    };

    /**
     * @brief 写到标准输出的 Sink。
     *
     * Trace/Debug/Info 走 out（默认 std::cout），Warning 及以上走 err（默认 std::cerr），
     * 这样把正常输出重定向到文件时，警告和错误仍会留在终端。
     */
    class ConsoleSink final : public LogSink
    {
    public:
        ConsoleSink();

        ConsoleSink(std::ostream& out, std::ostream& err);

        void write(const LogRecord& record) override;
        void flush() override;

    private:
        std::ostream* out_;
        std::ostream* err_;
        std::mutex mutex_;
    };

    /**
     * @brief 全局日志器。
     *
     * 进程内唯一的 Meyers 单例：第一次调用 instance() 时构造，并默认挂一个 ConsoleSink。
     * 级别过滤是原子读，sinks 由互斥量保护，因此可以从任意线程调用 log()；
     * 多个线程同时写时，输出顺序取决于加锁顺序，而不是调用顺序。
     */
    class Logger
    {
    public:
        /**
         * @brief 获取全局实例。
         */
        static Logger& instance();

        /**
         * @brief 设置最低输出级别（默认 Info）。
         */
        void set_min_level(LogLevel level) noexcept;

        /**
         * @brief 获取当前最低输出级别。
         */
        [[nodiscard]] LogLevel min_level() const noexcept;

        /**
         * @brief 判断某个级别是否会被输出。
         */
        [[nodiscard]] bool enabled(LogLevel level) const noexcept;

        /**
         * @brief 追加一个 Sink。
         *
         * @param sink 非空指针；为空时忽略。
         */
        void add_sink(std::shared_ptr<LogSink> sink);

        /**
         * @brief 移除全部 Sink。
         */
        void clear_sinks();

        /**
         * @brief 写入一条日志。
         *
         * @param level 级别。
         * @param category 类别。
         * @param message 已格式化的消息。
         * @param location 调用点，由 VKB_LOG_* 宏提供。
         * @note Error 及以上会立即 flush。
         */
        void log(LogLevel level, std::string_view category, std::string_view message,
                 SourceLocation location);

        /**
         * @brief 刷新所有 Sink。
         */
        void flush();

        Logger(const Logger&) = delete;
        Logger& operator=(const Logger&) = delete;

    private:
        Logger();

        mutable std::mutex mutex_;
        std::vector<std::shared_ptr<LogSink>> sinks_;
        std::atomic<LogLevel> min_level_{LogLevel::Info};
    };

    namespace detail {

        /**
         * @brief 流式日志的临时对象。
         *
         * 典型用法是配合 VKB_LOG_* 宏写成一条表达式：
         *
         *     VKB_LOG_INFO("gpu") << "selected " << name;
         *
         * 临时对象活到整条语句结束，析构时把攒好的流一次性交给 Logger，
         * 因此一次日志只加一次锁。
         */
        class LogMessage
        {
        public:
            LogMessage(LogLevel level, std::string_view category, SourceLocation location);

            ~LogMessage();

            LogMessage(const LogMessage&) = delete;
            LogMessage& operator=(const LogMessage&) = delete;

            template <typename T> LogMessage& operator<<(const T& value)
            {
                if (enabled_) {
                    stream_ << value;
                }
                return *this;
            }

        private:
            LogLevel level_;
            std::string_view category_;
            SourceLocation location_;
            bool enabled_;
            std::ostringstream stream_;
        };

    } // namespace detail

} // namespace vulkan_backend::utils

/**
 * @brief 构造一条流式日志，配合 operator<< 使用。
 *
 * 宏在调用处展开 __FILE__ / __LINE__，这样日志能指向真实调用点，
 * 而不是 Logger 内部。
 */
#define VKB_LOG(level, category)                                                                   \
    ::vulkan_backend::utils::detail::LogMessage(                                                   \
        level, (category),                                                                         \
        ::vulkan_backend::utils::SourceLocation{__FILE__, static_cast<std::uint32_t>(__LINE__)})

#define VKB_LOG_TRACE(category) VKB_LOG(::vulkan_backend::utils::LogLevel::Trace, category)
#define VKB_LOG_DEBUG(category) VKB_LOG(::vulkan_backend::utils::LogLevel::Debug, category)
#define VKB_LOG_INFO(category) VKB_LOG(::vulkan_backend::utils::LogLevel::Info, category)
#define VKB_LOG_WARN(category) VKB_LOG(::vulkan_backend::utils::LogLevel::Warning, category)
#define VKB_LOG_ERROR(category) VKB_LOG(::vulkan_backend::utils::LogLevel::Error, category)
#define VKB_LOG_CRITICAL(category) VKB_LOG(::vulkan_backend::utils::LogLevel::Critical, category)
