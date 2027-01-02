#pragma once

#include <string>
#include <exception>
#include "ExceptionAssert.hpp"

#include <functional>
#include <string_view>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <fstream>

#define LOG_LEVEL_TRACING       4
#define LOG_LEVEL_INFO          5
#define LOG_LEVEL_WARNING       6
#define LOG_LEVEL_ERROR         7

// 日志级别字符串
#define STR_LOG_LEVEL_TRACING   "trace"
#define STR_LOG_LEVEL_INFO      "info"
#define STR_LOG_LEVEL_WARNING   "warn"
#define STR_LOG_LEVEL_ERROR     "error"

#define LOG_LEVEL               LOG_LEVEL_INFO

#define LOG(strLog) do{ \
		std::time_t curTime = std::time(nullptr);\
		char buffer[64];\
		std::tm* local_time = std::localtime(&curTime);\
		std::strftime(buffer, 64, "[%Y-%m-%d %H:%M:%S]", local_time);\
		printf("%s %s ",buffer, (strLog)); \
		}while(false)
#define PRINT_FILE_LINE() printf("[file: %s, line: %d]", __FILE__, __LINE__)

namespace LT {
    namespace logger_detail {

        // 日志格式化的栈缓冲大小(字节, 含结尾 '\0')
        // 绝大多数日志在这个长度内完成格式化, 不触发堆分配
        inline constexpr size_t LOG_STACK_BUFFER_SIZE = 256;
        inline constexpr size_t LOG_WITH_FILE_STACK_BUFFER_SIZE = 512;

        // 格式化核心: 将 args 按 printf 规则格式化到 strStack 中 nPrefixLen 字节前缀之后
        // 放得下: 直接返回指向栈缓冲的视图, 仅一次 vsnprintf, 无堆分配(快速路径)
        // 放不下: 按所需长度在 strHeap 上动态分配并重新格式化, 长度不设上限
        // 返回的 string_view 仅在 strStack / strHeap 生命周期内有效
        inline std::string_view FormatLogV(
            char* strStack, size_t nStackSize, size_t nPrefixLen,
            std::string& strHeap, const char* strFormat, va_list args)
        {
            const size_t nRemain = nStackSize - nPrefixLen;
            // 先复制一份参数: 栈缓冲放不下时需要同一份参数重新格式化
            va_list argsRetry;
            va_copy(argsRetry, args);

            // 快速路径: 一次 vsnprintf 写入栈缓冲(返回应写入的字符数, 不含 '\0')
            const int nLen = vsnprintf(strStack + nPrefixLen, nRemain, strFormat, args);
            if (nLen >= 0 && static_cast<size_t>(nLen) < nRemain)
            {
                va_end(argsRetry);
                return std::string_view(strStack, nPrefixLen + static_cast<size_t>(nLen));
            }

            // 超长路径: 符合 C99 的 vsnprintf 截断时已返回完整长度, 直接按该长度分配
            // 返回负值(格式化失败)时再用 nullptr 查询一次所需长度
            int nNeed = nLen;
            if (nNeed < 0)
            {
                va_list argsQuery;
                va_copy(argsQuery, argsRetry);
                nNeed = vsnprintf(nullptr, 0, strFormat, argsQuery);
                va_end(argsQuery);
            }
            if (nNeed <= 0)
            {
                va_end(argsRetry);
                return std::string_view();
            }

            const size_t nTotal = nPrefixLen + static_cast<size_t>(nNeed);
            // +1 用于写入结尾 '\0', 格式化完成后截掉
            strHeap.resize(nTotal + 1);
            if (nPrefixLen > 0)
            {
                std::memcpy(strHeap.data(), strStack, nPrefixLen);
            }
            vsnprintf(strHeap.data() + nPrefixLen, static_cast<size_t>(nNeed) + 1, strFormat, argsRetry);
            va_end(argsRetry);
            strHeap.resize(nTotal);
            return strHeap;
        }

        // 动态长度格式化: 用法与 snprintf 相同(结果不写入调用方缓冲), 但长度不设上限
        // 返回的 string_view 指向 strStack 或 strHeap, 调用后需保证二者存活
#if defined(__GNUC__) || defined(__clang__)
        __attribute__((format(printf, 4, 5)))
#endif
        inline std::string_view FormatLog(
            char* strStack, size_t nStackSize, std::string& strHeap,
            const char* strFormat, ...)
        {
            va_list args;
            va_start(args, strFormat);
            std::string_view strResult = FormatLogV(strStack, nStackSize, 0, strHeap, strFormat, args);
            va_end(args);
            return strResult;
        }

        // 同上, 但在消息前追加 "[file: %s, line: %d] " 前缀
#if defined(__GNUC__) || defined(__clang__)
        __attribute__((format(printf, 6, 7)))
#endif
        inline std::string_view FormatLogWithFileLine(
            char* strStack, size_t nStackSize, std::string& strHeap,
            const char* strFile, int nLine, const char* strFormat, ...)
        {
            const int nPrefixLen = snprintf(strStack, nStackSize, "[file: %s, line: %d] ", strFile, nLine);
            // 前缀放不进栈缓冲(几乎不可能)时退化为只格式化消息
            const size_t nPrefix = (nPrefixLen > 0 && static_cast<size_t>(nPrefixLen) < nStackSize)
                ? static_cast<size_t>(nPrefixLen) : 0;

            va_list args;
            va_start(args, strFormat);
            std::string_view strResult = FormatLogV(strStack, nStackSize, nPrefix, strHeap, strFormat, args);
            va_end(args);
            return strResult;
        }

    } // namespace logger_detail
} // namespace LT



// 日志宏 格式化为字符串后通过class logger转发
// 已注册回调时交给回调 未注册时由logger输出到标准输出
// 用法与printf一致
// 长度不设上限: 短日志在栈缓冲上完成格式化(无堆分配), 超长时自动堆分配所需长度
#define LT_LOG_IMPL(strLoggerFunc, ...) do{ \
		char strLogStackBuf[LT::logger_detail::LOG_STACK_BUFFER_SIZE];\
		std::string strLogHeapBuf;\
		std::string_view strLogView = LT::logger_detail::FormatLog(\
			strLogStackBuf, sizeof(strLogStackBuf), strLogHeapBuf, __VA_ARGS__);\
		LT::logger::strLoggerFunc(strLogView);\
	}while(false)

#if LOG_LEVEL <= LOG_LEVEL_TRACING
#define LOG_TRACING(...) LT_LOG_IMPL(LogTrace, __VA_ARGS__)
#else
#define LOG_TRACING(...)
#endif

#if LOG_LEVEL <= LOG_LEVEL_INFO
#define LOG_INFO(...) LT_LOG_IMPL(LogInfo, __VA_ARGS__)
#else
#define LOG_INFO(...)
#endif

#if LOG_LEVEL <= LOG_LEVEL_WARNING
#define LOG_WARNING(...) LT_LOG_IMPL(LogWarning, __VA_ARGS__)
#else
#define LOG_WARNING(...)
#endif

#if LOG_LEVEL <= LOG_LEVEL_ERROR
#define LOG_ERROR(...) LT_LOG_IMPL(LogError, __VA_ARGS__)
// 附带文件名和行号
#define LOG_ERROR_WITH_FILE(...) do{ \
		char strLogStackBuf[LT::logger_detail::LOG_WITH_FILE_STACK_BUFFER_SIZE];\
		std::string strLogHeapBuf;\
		std::string_view strLogView = LT::logger_detail::FormatLogWithFileLine(\
			strLogStackBuf, sizeof(strLogStackBuf), strLogHeapBuf, __FILE__, __LINE__, __VA_ARGS__);\
		LT::logger::LogError(strLogView);\
	}while(false)
#else
#define LOG_ERROR(...)
#define LOG_ERROR_WITH_FILE(...)
#endif


#define RENDERER_ASSERT(mr_bAssert, ...) do{ \
    if(!(mr_bAssert)) \
        {\
            LOG("[ASSERT_FAILED]"); \
            PRINT_FILE_LINE();\
            char strMsgStackBuf[LT::logger_detail::LOG_STACK_BUFFER_SIZE];\
            std::string strMsgHeapBuf;\
            std::string strMsgView = std::string(LT::logger_detail::FormatLog(\
                strMsgStackBuf, sizeof(strMsgStackBuf), strMsgHeapBuf, __VA_ARGS__));\
            printf("%s\n", strMsgView.c_str());\
            throw LT::ExceptionAssert(strMsgView);\
    }}\
while(false)

namespace LT {
    // 日志单例
    // 将日志以回调的形式转发给已注册的接收者(例如渲染到屏幕上的日志)
    // 未注册回调时输出到标准输出
    // 日志额外写入 ./log/ 下的日志文件
    class logger {
    private:
        std::function<void(int, std::string_view, void*)> m_funcOnLog;
        void* m_pUserData;

        // 日志文件
        std::ofstream m_fileLog;
        // 上一次flush的时间(秒)
        std::time_t m_nLastFlushTime;

        logger();
        ~logger();

        // 创建日志文件 ./log/year-month-day-hour-min-second_[RandomInteger].log
        void InitLogFile();

        // 五法则 禁止拷贝和移动
        logger& operator = (const logger&) = delete;
        logger& operator = (logger&&) = delete;

        logger(const logger&) = delete;
        logger(logger&&) = delete;

        template<int log_level>
        void Log(std::string_view strLog) {
            // 日志级别转字符串
            const char* pStrLevel = "unknown";
            if constexpr (log_level == LOG_LEVEL_TRACING)
            {
                pStrLevel = STR_LOG_LEVEL_TRACING;
            }
            else if constexpr (log_level == LOG_LEVEL_INFO)
            {
                pStrLevel = STR_LOG_LEVEL_INFO;
            }
            else if constexpr (log_level == LOG_LEVEL_WARNING)
            {
                pStrLevel = STR_LOG_LEVEL_WARNING;
            }
            else if constexpr (log_level == LOG_LEVEL_ERROR)
            {
                pStrLevel = STR_LOG_LEVEL_ERROR;
            }

            // 组装一行日志 [log_level][hour:min:second] ...
            std::time_t curTime = std::time(nullptr);
            std::tm* pLocalTime = std::localtime(&curTime);
            char strTime[16];
            snprintf(strTime, sizeof(strTime), "%02d:%02d:%02d",
                pLocalTime->tm_hour,
                pLocalTime->tm_min,
                pLocalTime->tm_sec
            );

            std::string strLine;
            strLine.reserve(strLog.size() + 32);
            strLine += '[';
            strLine += pStrLevel;
            strLine += "][";
            strLine += strTime;
            strLine += "] ";
            strLine.append(strLog);

            // 额外输出到文件
            if (m_fileLog.is_open())
            {
                m_fileLog << strLine << '\n';

                // 降低flush频率 每秒最多flush一次
                // 错误日志立即flush
                bool bFlush = (curTime - m_nLastFlushTime >= 1);
                if constexpr (log_level == LOG_LEVEL_ERROR)
                {
                    bFlush = true;
                }

                if (bFlush)
                {
                    m_fileLog.flush();
                    m_nLastFlushTime = curTime;
                }
            }

            if (m_funcOnLog)
            {
                m_funcOnLog(log_level, strLog, m_pUserData);
                return;
            }

            // 未注册回调 输出到标准输出
            printf("%s\n", strLine.c_str());
        }

        static logger* s_pInstance;

    public:
        static logger& GetInstance();

        // 注册日志回调 pUserData 原样传回 不转移所有权
        // 同一时间只保留一个回调 重复注册会覆盖
        void RegisterOnLog(const std::function<void(int, std::string_view, void*)>& funcOnLog, void* pUserData);
        void UnregisterOnLog();

        // strLog 仅在回调调用期间有效 需要保留请自行拷贝
        static void LogTrace(std::string_view strLog);
        static void LogInfo(std::string_view strLog);
        static void LogWarning(std::string_view strLog);
        static void LogError(std::string_view strLog);
    };

} // namespace LT