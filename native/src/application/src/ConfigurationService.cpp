#include "idms/app/ConfigurationService.h"

#include <cstdlib>
#include <memory>

#include "idms/app/AuthService.h"
#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::NowEpochMs;
using idms::core::Result;
using idms::domain::AppSetting;
using idms::domain::DomainEvent;
using idms::domain::DomainEventType;
using idms::domain::Permissions::kConfigWrite;

ConfigurationService::ConfigurationService(idms::domain::IConfigRepository& repo,
                                           idms::domain::EventBus& eventBus,
                                           AuditTrailService& auditService)
    : repo_(repo), eventBus_(eventBus), auditService_(auditService) {}

void ConfigurationService::ReloadCache() {
    auto res = repo_.GetAll();
    if (res.IsError()) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.clear();
    const std::vector<AppSetting>& list = res.Value();
    for (std::size_t i = 0U; i < list.size(); ++i) {
        cache_[list[i].key] = list[i];
    }
}

std::string ConfigurationService::GetString(const std::string& key,
                                            const std::string& defaultVal) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = cache_.find(key);
    return (it == cache_.end()) ? defaultVal : it->second.value;
}

int ConfigurationService::GetInt(const std::string& key, int defaultVal) const {
    const std::string raw = GetString(key);
    if (raw.empty()) {
        return defaultVal;
    }
    char* endPtr = nullptr;
    const long val = std::strtol(raw.c_str(), &endPtr, 10);
    if (endPtr == nullptr || *endPtr != '\0') {
        return defaultVal;
    }
    return static_cast<int>(val);
}

double ConfigurationService::GetDouble(const std::string& key, double defaultVal) const {
    const std::string raw = GetString(key);
    if (raw.empty()) {
        return defaultVal;
    }
    char* endPtr = nullptr;
    const double val = std::strtod(raw.c_str(), &endPtr);
    if (endPtr == nullptr || *endPtr != '\0') {
        return defaultVal;
    }
    return val;
}

bool ConfigurationService::GetBool(const std::string& key, bool defaultVal) const {
    const std::string raw = GetString(key);
    if (raw == "true" || raw == "TRUE" || raw == "1") return true;
    if (raw == "false" || raw == "FALSE" || raw == "0") return false;
    return defaultVal;
}

Result<std::vector<AppSetting>> ConfigurationService::GetAllSettings() const {
    return repo_.GetAll();
}

Result<std::vector<AppSetting>> ConfigurationService::GetByCategory(
    const std::string& category) const {
    return repo_.GetByCategory(category);
}

Result<void> ConfigurationService::UpdateSetting(const AuthService& auth,
                                                 const std::string& key,
                                                 const std::string& newValue,
                                                 const std::string& valueType,
                                                 const std::string& category,
                                                 const std::string& description) {
    auto perm = auth.RequirePermission(kConfigWrite);
    if (perm.IsError()) {
        return perm;
    }
    if (key.empty()) {
        return Result<void>::Err(idms::core::ErrorCode::InvalidArgument,
                                 "Setting key cannot be empty.");
    }

    const AuthSession session = auth.GetCurrentSession();
    AppSetting setting;
    setting.key = key;
    setting.value = newValue;
    setting.valueType = valueType;
    setting.category = category;
    setting.description = description;
    setting.updatedByUserId = session.userId;

    auto res = repo_.Upsert(setting);
    if (res.IsError()) {
        return res;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        cache_[key] = setting;
    }

    auditService_.Record(session.userId, session.username, "CONFIG", "UPDATE_SETTING",
                         key, "{\"value\":\"" + newValue + "\"}");

    auto payload = std::make_shared<AppSetting>(setting);
    eventBus_.Publish(DomainEvent::Create(DomainEventType::ConfigChanged, payload, NowEpochMs()));
    return Result<void>::Ok();
}

}  // namespace app
}  // namespace idms
