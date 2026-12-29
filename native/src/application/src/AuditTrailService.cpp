#include "idms/app/AuditTrailService.h"

#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::LogLevel;
using idms::core::NowEpochMs;
using idms::core::Result;
using idms::domain::AuditLogEntry;

AuditTrailService::AuditTrailService(idms::domain::IAuditLogRepository& auditRepo,
                                     idms::core::ILogger* logger)
    : auditRepo_(auditRepo), logger_(logger) {}

void AuditTrailService::Record(std::int64_t userId,
                               const std::string& username,
                               const std::string& category,
                               const std::string& action,
                               const std::string& targetId,
                               const std::string& detailsJson,
                               const std::string& correlationId) {
    AuditLogEntry entry;
    entry.timestampMs = NowEpochMs();
    entry.userId = userId;
    entry.username = username.empty() ? "system" : username;
    entry.category = category;
    entry.action = action;
    entry.targetId = targetId;
    entry.detailsJson = detailsJson.empty() ? "{}" : detailsJson;
    entry.correlationId = correlationId;

    auto res = auditRepo_.Append(entry);
    if (res.IsError() && logger_ != nullptr) {
        logger_->Log(LogLevel::Error,
                     "AuditTrail",
                     "Failed to persist audit entry (" + action + "): " + res.GetError().Format(),
                     correlationId);
    } else if (logger_ != nullptr) {
        logger_->Log(LogLevel::Info,
                     "Audit:" + category,
                     entry.username + " -> " + action +
                         (targetId.empty() ? std::string() : " [" + targetId + "]"),
                     correlationId);
    }
}

Result<std::vector<AuditLogEntry>> AuditTrailService::QueryRecent(
    const std::string& categoryFilter,
    std::size_t limit) const {
    return auditRepo_.QueryRecent(categoryFilter, limit);
}

}  // namespace app
}  // namespace idms
