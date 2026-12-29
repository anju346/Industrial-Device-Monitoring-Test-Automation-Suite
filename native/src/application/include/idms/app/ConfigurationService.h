#ifndef IDMS_APP_CONFIGURATION_SERVICE_H_
#define IDMS_APP_CONFIGURATION_SERVICE_H_

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "idms/app/AuditTrailService.h"
#include "idms/core/Error.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IRepositories.h"

namespace idms {
namespace app {

class AuthService;

// Thread-safe cached configuration service with RBAC-protected mutations.
class ConfigurationService {
public:
    ConfigurationService(idms::domain::IConfigRepository& repo,
                         idms::domain::EventBus& eventBus,
                         AuditTrailService& auditService);

    void ReloadCache();

    std::string GetString(const std::string& key, const std::string& defaultVal = std::string()) const;
    int GetInt(const std::string& key, int defaultVal) const;
    double GetDouble(const std::string& key, double defaultVal) const;
    bool GetBool(const std::string& key, bool defaultVal) const;

    idms::core::Result<std::vector<idms::domain::AppSetting>> GetAllSettings() const;
    idms::core::Result<std::vector<idms::domain::AppSetting>> GetByCategory(
        const std::string& category) const;

    idms::core::Result<void> UpdateSetting(const AuthService& auth,
                                           const std::string& key,
                                           const std::string& newValue,
                                           const std::string& valueType = "STRING",
                                           const std::string& category = "GENERAL",
                                           const std::string& description = std::string());

private:
    idms::domain::IConfigRepository& repo_;
    idms::domain::EventBus& eventBus_;
    AuditTrailService& auditService_;
    mutable std::mutex mutex_;
    std::map<std::string, idms::domain::AppSetting> cache_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_CONFIGURATION_SERVICE_H_
