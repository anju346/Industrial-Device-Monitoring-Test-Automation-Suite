#ifndef IDMS_APP_AUDIT_TRAIL_SERVICE_H_
#define IDMS_APP_AUDIT_TRAIL_SERVICE_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "idms/core/Error.h"
#include "idms/core/ILogger.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IRepositories.h"

namespace idms {
namespace app {

class AuditTrailService {
public:
    AuditTrailService(idms::domain::IAuditLogRepository& auditRepo,
                      idms::core::ILogger* logger = nullptr);

    void Record(std::int64_t userId,
                const std::string& username,
                const std::string& category,
                const std::string& action,
                const std::string& targetId = std::string(),
                const std::string& detailsJson = "{}",
                const std::string& correlationId = std::string());

    idms::core::Result<std::vector<idms::domain::AuditLogEntry>> QueryRecent(
        const std::string& categoryFilter,
        std::size_t limit = 200U) const;

private:
    idms::domain::IAuditLogRepository& auditRepo_;
    idms::core::ILogger* logger_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_AUDIT_TRAIL_SERVICE_H_
