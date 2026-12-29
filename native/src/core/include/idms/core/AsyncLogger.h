#ifndef IDMS_CORE_ASYNC_LOGGER_H_
#define IDMS_CORE_ASYNC_LOGGER_H_

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "idms/core/BoundedBlockingQueue.h"
#include "idms/core/Compat.h"
#include "idms/core/ILogger.h"

namespace idms {
namespace core {

enum class LogFormat {
    StructuredText,
    JsonLines
};

struct LoggerConfig {
    std::string filePath;            // Empty = in-memory ring buffer only (useful for tests/bootstrap)
    LogLevel minLevel;
    LogFormat format;
    std::size_t maxFileBytes;        // Rotation threshold in bytes
    std::size_t maxBackupFiles;      // Number of rotated backup files to retain
    std::size_t queueCapacity;       // Async producer-consumer queue size
    std::size_t recentRingCapacity;  // In-memory snapshot capacity for UI Log Viewer
    bool mirrorToStderr;

    LoggerConfig()
        : filePath(),
          minLevel(LogLevel::Info),
          format(LogFormat::StructuredText),
          maxFileBytes(5U * 1024U * 1024U),
          maxBackupFiles(5U),
          queueCapacity(8192U),
          recentRingCapacity(5000U),
          mirrorToStderr(false) {}
};

// ---------------------------------------------------------------------------
// Thread-safe Asynchronous Rotating Structured Logger.
// Implements ILogger and exposes Meyers' Singleton via Instance().
// Isolated instances may also be constructed explicitly for unit testing.
// ---------------------------------------------------------------------------
class AsyncLogger : public ILogger, public NonMovable {
public:
    static AsyncLogger& Instance();

    explicit AsyncLogger(const LoggerConfig& config = LoggerConfig());
    ~AsyncLogger() noexcept override;

    // Reconfigures and (re)starts the background writer thread cleanly.
    void Configure(const LoggerConfig& config);

    // Drains pending records and stops the background writer thread.
    void Shutdown() noexcept;

    void Log(LogLevel level,
             const std::string& component,
             const std::string& message,
             const std::string& correlationId = std::string()) override;

    void SetMinLevel(LogLevel level) noexcept override;
    LogLevel GetMinLevel() const noexcept override;

    std::vector<LogRecord> GetRecentRecords(std::size_t maxCount) const override;
    void Flush() override;

    std::uint64_t DroppedRecordCount() const;
    bool IsRunning() const noexcept;

private:
    void StartWriterLocked();
    void StopWriter() noexcept;
    void WriterLoop();
    void WriteRecordToSink(const LogRecord& record);
    void OpenFileLocked();
    void RotateFilesIfNeeded(std::size_t incomingBytes);
    static std::string FormatRecord(const LogRecord& record, LogFormat format);
    static std::string EscapeJson(const std::string& input);

    mutable std::mutex lifecycleMutex_;
    LoggerConfig config_;

    std::atomic<int> minLevel_;
    std::atomic<std::uint64_t> nextSequence_;
    std::atomic<bool> running_;
    std::atomic<std::uint64_t> enqueuedCount_;
    std::atomic<std::uint64_t> processedCount_;

    std::unique_ptr<BoundedBlockingQueue<LogRecord>> queue_;
    std::thread writerThread_;

    std::mutex flushMutex_;
    std::condition_variable flushCv_;

    mutable std::mutex recentMutex_;
    std::deque<LogRecord> recentRecords_;
    std::size_t recentCapacity_;

    std::mutex fileMutex_;
    std::ofstream fileStream_;
    std::size_t currentFileBytes_;
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_ASYNC_LOGGER_H_
