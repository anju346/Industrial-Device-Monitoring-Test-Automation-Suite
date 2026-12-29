#ifndef IDMS_APP_AUTH_SERVICE_H_
#define IDMS_APP_AUTH_SERVICE_H_

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "idms/app/AuditTrailService.h"
#include "idms/core/Error.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IRepositories.h"
#include "idms/infra/security/WindowsPasswordHasher.h"

namespace idms {
namespace app {

struct AuthSession {
    bool authenticated;
    std::int64_t userId;
    std::string username;
    std::string displayName;
    std::string roleName;
    std::unordered_set<std::string> permissions;
    std::string loginAtUtc;

    AuthSession() : authenticated(false), userId(0) {}

    bool HasPermission(const std::string& key) const {
        return authenticated && (permissions.find(key) != permissions.end());
    }
};

// Manages authentication, brute-force account lockout, session state, RBAC
// permission enforcement, and Admin user management.
class AuthService {
public:
    AuthService(idms::domain::IUserRepository& userRepo,
                const idms::infra::IPasswordHasher& hasher,
                idms::domain::EventBus& eventBus,
                AuditTrailService& auditService);

    void ConfigureLockoutPolicy(int maxFailedAttempts, int lockoutMinutes) noexcept;

    // Seeds demo accounts (admin/engineer/operator/viewer) only if DB has no users.
    idms::core::Result<void> EnsureDefaultUsersSeeded();

    idms::core::Result<AuthSession> Login(const std::string& username,
                                          const std::string& password);
    void Logout();

    AuthSession GetCurrentSession() const;
    bool IsAuthenticated() const;
    bool HasPermission(const std::string& permissionKey) const;
    idms::core::Result<void> RequirePermission(const std::string& permissionKey) const;

    // Admin user management (requires Permissions::kUserAdmin)
    idms::core::Result<std::int64_t> CreateUser(const std::string& username,
                                                const std::string& displayName,
                                                const std::string& plaintextPassword,
                                                const std::string& roleName);
    idms::core::Result<void> SetUserActive(std::int64_t userId, bool active);
    idms::core::Result<std::vector<idms::domain::UserAccount>> ListUsers() const;
    idms::core::Result<std::vector<idms::domain::Role>> ListRoles() const;

private:
    void PublishSessionChanged(const AuthSession& session);

    idms::domain::IUserRepository& userRepo_;
    const idms::infra::IPasswordHasher& hasher_;
    idms::domain::EventBus& eventBus_;
    AuditTrailService& auditService_;

    mutable std::mutex mutex_;
    AuthSession session_;
    int maxFailedAttempts_;
    int lockoutMinutes_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_AUTH_SERVICE_H_
