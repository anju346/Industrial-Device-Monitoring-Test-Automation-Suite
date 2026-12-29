#ifndef IDMS_CORE_TIME_UTILS_H_
#define IDMS_CORE_TIME_UTILS_H_

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <random>
#include <sstream>
#include <string>
#include <thread>

namespace idms {
namespace core {

inline std::int64_t NowEpochMs() noexcept {
    const auto now = std::chrono::system_clock::now();
    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch());
    return static_cast<std::int64_t>(duration.count());
}

inline std::uint64_t CurrentThreadIdHash() noexcept {
    return static_cast<std::uint64_t>(std::hash<std::thread::id>()(std::this_thread::get_id()));
}

inline std::string FormatUtcIso8601(std::int64_t epochMs) {
    const std::int64_t seconds = (epochMs >= 0) ? (epochMs / 1000) : ((epochMs - 999) / 1000);
    const std::int64_t millis = epochMs - (seconds * 1000);
    const std::time_t rawTime = static_cast<std::time_t>(seconds);

    std::tm utcTime = {};
    gmtime_s(&utcTime, &rawTime);

    char buffer[96];
    std::snprintf(
        buffer,
        sizeof(buffer),
        "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
        utcTime.tm_year + 1900,
        utcTime.tm_mon + 1,
        utcTime.tm_mday,
        utcTime.tm_hour,
        utcTime.tm_min,
        utcTime.tm_sec,
        static_cast<int>(millis));
    return std::string(buffer);
}

// ---------------------------------------------------------------------------
// Thread-safe correlation ID generator (no external UUID library needed)
// Format: "CID-<epochHex>-<seqHex>-<randHex>"
// ---------------------------------------------------------------------------
class CorrelationIdGenerator {
public:
    static std::string Next(const char* prefix = "CID") {
        static std::atomic<std::uint64_t> sequence(1);
        static const std::uint64_t instanceSalt = GenerateSalt();

        const std::uint64_t seq = sequence.fetch_add(1, std::memory_order_relaxed);
        const std::uint64_t nowMs = static_cast<std::uint64_t>(NowEpochMs());

        std::ostringstream oss;
        oss << (prefix != nullptr ? prefix : "CID")
            << '-'
            << std::hex << std::setfill('0')
            << std::setw(11) << nowMs
            << '-'
            << std::setw(6) << (seq & 0xFFFFFFULL)
            << '-'
            << std::setw(8) << (instanceSalt & 0xFFFFFFFFULL);
        return oss.str();
    }

private:
    static std::uint64_t GenerateSalt() {
        std::random_device rd;
        std::mt19937_64 engine(
            (static_cast<std::uint64_t>(rd()) << 32) ^
            static_cast<std::uint64_t>(NowEpochMs()));
        return engine();
    }
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_TIME_UTILS_H_
