#include "idms/core/AsyncLogger.h"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>

#include "idms/core/TimeUtils.h"

namespace idms {
namespace core {

namespace {

bool FileExists(const std::string& path) {
    std::ifstream probe(path.c_str(), std::ios::binary);
    return probe.good();
}

std::size_t QueryFileSize(const std::string& path) {
    std::ifstream probe(path.c_str(), std::ios::binary | std::ios::ate);
    if (!probe.good()) {
        return 0U;
    }
    const std::streampos endPos = probe.tellg();
    if (endPos < 0) {
        return 0U;
    }
    return static_cast<std::size_t>(endPos);
}

std::string MakeBackupPath(const std::string& basePath, std::size_t index) {
    std::ostringstream oss;
    oss << basePath << '.' << index;
    return oss.str();
}

}  // namespace

AsyncLogger& AsyncLogger::Instance() {
    // C++11 guarantees thread-safe initialization of function-local statics.
    static AsyncLogger instance;
    return instance;
}

AsyncLogger::AsyncLogger(const LoggerConfig& config)
    : config_(config),
      minLevel_(static_cast<int>(config.minLevel)),
      nextSequence_(1U),
      running_(false),
      enqueuedCount_(0U),
      processedCount_(0U),
      recentCapacity_(config.recentRingCapacity),
      currentFileBytes_(0U) {
    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    StartWriterLocked();
}

AsyncLogger::~AsyncLogger() noexcept {
    Shutdown();
}

void AsyncLogger::Configure(const LoggerConfig& config) {
    StopWriter();

    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    config_ = config;
    minLevel_.store(static_cast<int>(config.minLevel), std::memory_order_release);

    {
        std::lock_guard<std::mutex> recentLock(recentMutex_);
        recentCapacity_ = config.recentRingCapacity;
        while (recentRecords_.size() > recentCapacity_) {
            recentRecords_.pop_front();
        }
    }

    {
        std::lock_guard<std::mutex> fileLock(fileMutex_);
        if (fileStream_.is_open()) {
            fileStream_.flush();
            fileStream_.close();
        }
        currentFileBytes_ = 0U;
        OpenFileLocked();
    }

    StartWriterLocked();
}

void AsyncLogger::Shutdown() noexcept {
    StopWriter();

    std::lock_guard<std::mutex> fileLock(fileMutex_);
    try {
        if (fileStream_.is_open()) {
            fileStream_.flush();
            fileStream_.close();
        }
    } catch (...) {
        // Destructor/shutdown path must remain noexcept.
    }
}

void AsyncLogger::StartWriterLocked() {
    const std::size_t qCap = (config_.queueCapacity == 0U) ? 1024U : config_.queueCapacity;
    queue_ = MakeUnique<BoundedBlockingQueue<LogRecord>>(qCap, BackpressurePolicy::DropOldest);
    enqueuedCount_.store(0U, std::memory_order_release);
    processedCount_.store(0U, std::memory_order_release);

    {
        std::lock_guard<std::mutex> fileLock(fileMutex_);
        if (!fileStream_.is_open() && !config_.filePath.empty()) {
            OpenFileLocked();
        }
    }

    running_.store(true, std::memory_order_release);
    writerThread_ = std::thread(&AsyncLogger::WriterLoop, this);
}

void AsyncLogger::StopWriter() noexcept {
    std::thread threadToJoin;
    {
        std::lock_guard<std::mutex> lock(lifecycleMutex_);
        if (!running_.load(std::memory_order_acquire) && !writerThread_.joinable()) {
            return;
        }
        running_.store(false, std::memory_order_release);
        if (queue_) {
            queue_->Close();
        }
        if (writerThread_.joinable()) {
            threadToJoin = std::move(writerThread_);
        }
    }

    if (threadToJoin.joinable()) {
        try {
            threadToJoin.join();
        } catch (...) {
            // Suppress join errors during noexcept shutdown.
        }
    }

    flushCv_.notify_all();
}

void AsyncLogger::Log(LogLevel level,
                      const std::string& component,
                      const std::string& message,
                      const std::string& correlationId) {
    if (static_cast<int>(level) < minLevel_.load(std::memory_order_acquire)) {
        return;
    }

    LogRecord record;
    record.sequence = nextSequence_.fetch_add(1U, std::memory_order_relaxed);
    record.timestampMs = NowEpochMs();
    record.threadId = CurrentThreadIdHash();
    record.level = level;
    record.component = component;
    record.message = message;
    record.correlationId = correlationId;

    // Update in-memory ring buffer snapshot for UI Log Viewer.
    {
        std::lock_guard<std::mutex> recentLock(recentMutex_);
        if (recentCapacity_ > 0U) {
            if (recentRecords_.size() >= recentCapacity_) {
                recentRecords_.pop_front();
            }
            recentRecords_.push_back(record);
        }
    }

    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    if (!running_.load(std::memory_order_acquire) || !queue_) {
        return;
    }

    // Track only successfully accepted records (DropOldest still leaves size stable,
    // so track target processed delta safely via Flush()).
    enqueuedCount_.fetch_add(1U, std::memory_order_release);
    if (!queue_->Push(std::move(record))) {
        std::lock_guard<std::mutex> flushLock(flushMutex_);
        processedCount_.fetch_add(1U, std::memory_order_release);
        flushCv_.notify_all();
    }
}

void AsyncLogger::SetMinLevel(LogLevel level) noexcept {
    minLevel_.store(static_cast<int>(level), std::memory_order_release);
}

LogLevel AsyncLogger::GetMinLevel() const noexcept {
    return static_cast<LogLevel>(minLevel_.load(std::memory_order_acquire));
}

std::vector<LogRecord> AsyncLogger::GetRecentRecords(std::size_t maxCount) const {
    std::lock_guard<std::mutex> recentLock(recentMutex_);
    const std::size_t available = recentRecords_.size();
    const std::size_t count = (maxCount == 0U || maxCount > available) ? available : maxCount;
    const std::size_t startIdx = available - count;

    std::vector<LogRecord> snapshot;
    snapshot.reserve(count);
    for (std::size_t i = startIdx; i < available; ++i) {
        snapshot.push_back(recentRecords_[i]);
    }
    return snapshot;
}

void AsyncLogger::Flush() {
    std::uint64_t target = 0U;
    {
        std::lock_guard<std::mutex> lock(lifecycleMutex_);
        if (!running_.load(std::memory_order_acquire)) {
            return;
        }
        target = enqueuedCount_.load(std::memory_order_acquire);
    }

    {
        std::unique_lock<std::mutex> flushLock(flushMutex_);
        flushCv_.wait_for(flushLock, std::chrono::seconds(2), [this, target]() {
            return !running_.load(std::memory_order_acquire) ||
                   (processedCount_.load(std::memory_order_acquire) + DroppedRecordCount()) >= target;
        });
    }

    std::lock_guard<std::mutex> fileLock(fileMutex_);
    if (fileStream_.is_open()) {
        fileStream_.flush();
    }
}

std::uint64_t AsyncLogger::DroppedRecordCount() const {
    std::lock_guard<std::mutex> lock(lifecycleMutex_);
    if (!queue_) {
        return 0U;
    }
    return queue_->DroppedCount();
}

bool AsyncLogger::IsRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

void AsyncLogger::WriterLoop() {
    LogRecord record;
    while (queue_ && queue_->Pop(record)) {
        try {
            WriteRecordToSink(record);
        } catch (...) {
            // Never allow logging sink failures to crash background worker.
        }

        {
            std::lock_guard<std::mutex> flushLock(flushMutex_);
            processedCount_.fetch_add(1U, std::memory_order_release);
        }
        flushCv_.notify_all();
    }

    std::lock_guard<std::mutex> fileLock(fileMutex_);
    if (fileStream_.is_open()) {
        fileStream_.flush();
    }
}

void AsyncLogger::WriteRecordToSink(const LogRecord& record) {
    LogFormat format = LogFormat::StructuredText;
    bool mirror = false;
    {
        // Snapshot immutable formatting settings without holding fileMutex_.
        format = config_.format;
        mirror = config_.mirrorToStderr;
    }

    const std::string line = FormatRecord(record, format);

    if (mirror) {
        std::cerr << line << '\n';
    }

    std::lock_guard<std::mutex> fileLock(fileMutex_);
    if (!fileStream_.is_open()) {
        return;
    }

    const std::size_t incomingBytes = line.size() + 1U;
    RotateFilesIfNeeded(incomingBytes);

    if (fileStream_.is_open()) {
        fileStream_ << line << '\n';
        currentFileBytes_ += incomingBytes;
        if (record.level >= LogLevel::Error) {
            fileStream_.flush();
        }
    }
}

void AsyncLogger::OpenFileLocked() {
    if (config_.filePath.empty()) {
        return;
    }
    currentFileBytes_ = QueryFileSize(config_.filePath);
    fileStream_.open(config_.filePath.c_str(), std::ios::out | std::ios::app | std::ios::binary);
}

void AsyncLogger::RotateFilesIfNeeded(std::size_t incomingBytes) {
    if (config_.filePath.empty() || config_.maxFileBytes == 0U) {
        return;
    }
    if (currentFileBytes_ + incomingBytes <= config_.maxFileBytes || currentFileBytes_ == 0U) {
        return;
    }

    if (fileStream_.is_open()) {
        fileStream_.flush();
        fileStream_.close();
    }

    if (config_.maxBackupFiles > 0U) {
        // Delete oldest backup first.
        const std::string oldest = MakeBackupPath(config_.filePath, config_.maxBackupFiles);
        if (FileExists(oldest)) {
            std::remove(oldest.c_str());
        }

        // Shift backups upward: .(N-1) -> .N
        for (std::size_t i = config_.maxBackupFiles; i > 1U; --i) {
            const std::string src = MakeBackupPath(config_.filePath, i - 1U);
            const std::string dst = MakeBackupPath(config_.filePath, i);
            if (FileExists(src)) {
                std::remove(dst.c_str());
                std::rename(src.c_str(), dst.c_str());
            }
        }

        // Move active file -> .1
        const std::string firstBackup = MakeBackupPath(config_.filePath, 1U);
        std::remove(firstBackup.c_str());
        std::rename(config_.filePath.c_str(), firstBackup.c_str());
    } else {
        std::remove(config_.filePath.c_str());
    }

    currentFileBytes_ = 0U;
    fileStream_.open(config_.filePath.c_str(), std::ios::out | std::ios::trunc | std::ios::binary);
}

std::string AsyncLogger::FormatRecord(const LogRecord& record, LogFormat format) {
    const std::string ts = FormatUtcIso8601(record.timestampMs);
    const char* lvl = LogLevelToString(record.level);

    std::ostringstream oss;
    if (format == LogFormat::JsonLines) {
        oss << "{\"seq\":" << record.sequence
            << ",\"ts\":\"" << ts << '"'
            << ",\"lvl\":\"" << lvl << '"'
            << ",\"tid\":" << record.threadId
            << ",\"cmp\":\"" << EscapeJson(record.component) << '"';
        if (!record.correlationId.empty()) {
            oss << ",\"cid\":\"" << EscapeJson(record.correlationId) << '"';
        }
        oss << ",\"msg\":\"" << EscapeJson(record.message) << "\"}";
    } else {
        oss << ts
            << " [" << std::left << std::setw(5) << lvl << "] "
            << "[tid:" << record.threadId << "] "
            << "[" << record.component << "]";
        if (!record.correlationId.empty()) {
            oss << " [cid:" << record.correlationId << "]";
        }
        oss << " " << record.message;
    }
    return oss.str();
}

std::string AsyncLogger::EscapeJson(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 8U);
    for (std::size_t i = 0U; i < input.size(); ++i) {
        const char ch = input[i];
        switch (ch) {
            case '\"': out.append("\\\""); break;
            case '\\': out.append("\\\\"); break;
            case '\b': out.append("\\b"); break;
            case '\f': out.append("\\f"); break;
            case '\n': out.append("\\n"); break;
            case '\r': out.append("\\r"); break;
            case '\t': out.append("\\t"); break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20U) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned int>(static_cast<unsigned char>(ch)));
                    out.append(buf);
                } else {
                    out.push_back(ch);
                }
                break;
        }
    }
    return out;
}

}  // namespace core
}  // namespace idms
