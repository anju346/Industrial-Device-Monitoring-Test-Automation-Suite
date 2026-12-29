#include "idms/app/AuthService.h"

#include <memory>

#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::ErrorCode;
using idms::core::FormatUtcIso8601;
using idms::core::NowEpochMs;
using idms::core::Result;
using idms::domain::DomainEvent;
using idms::domain::DomainEventType;
using idms::domain::Role;
using idms::domain::UserAccount;
using namespace idms::domain::Permissions;

AuthService::AuthService(idms::domain::IUserRepository& userRepo,
                         const idms::infra::IPasswordHasher& hasher,
                         idms::domain::EventBus& eventBus,
                         AuditTrailService& auditService)
    : userRepo_(userRepo),
      hasher_(hasher),
      eventBus_(eventBus),
      auditService_(auditService),
      maxFailedAttempts_(5),
      lockoutMinutes_(15) {}

void AuthService::ConfigureLockoutPolicy(int maxFailedAttempts, int lockoutMinutes) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    maxFailedAttempts_ = (maxFailedAttempts > 0) ? maxFailedAttempts : 5;
    lockoutMinutes_ = (lockoutMinutes > 0) ? lockoutMinutes : 15;
}

Result<void> AuthService::EnsureDefaultUsersSeeded() {
    auto existing = userRepo_.FindAllUsers();
    if (existing.IsError()) {
        return Result<void>::Err(existing.GetError());
    }
    if (!existing.Value().empty()) {
        return Result<void>::Ok();
    }

    auto rolesRes = userRepo_.FindAllRoles();
    if (rolesRes.IsError()) {
        return Result<void>::Err(rolesRes.GetError());
    }
    const std::vector<Role>& roles = rolesRes.Value();

    struct SeedSpec {
        const char* username;
        const char* display;
        const char* password;
        const char* roleName;
    };
    const SeedSpec seeds[] = {
        { "admin",    "System Administrator", "Admin@123", "Admin" },
        { "engineer", "Test Engineer",        "Eng@123",   "Engineer" },
        { "operator", "Shift Operator",       "Op@123",    "Operator" },
        { "viewer",   "Read-Only Viewer",     "View@123",  "Viewer" }
    };

    for (std::size_t i = 0U; i < sizeof(seeds) / sizeof(seeds[0]); ++i) {
        std::int64_t roleId = 0;
        for (std::size_t r = 0U; r < roles.size(); ++r) {
            if (roles[r].name == seeds[i].roleName) {
                roleId = roles[r].roleId;
                break;
            }
        }
        if (roleId == 0) {
            continue;
        }
        auto hashed = hasher_.HashPassword(seeds[i].password);
        if (hashed.IsError()) {
            return Result<void>::Err(hashed.GetError());
        }
        UserAccount u;
        u.username = seeds[i].username;
        u.displayName = seeds[i].display;
        u.passwordHash = hashed.Value().hash;
        u.passwordSalt = hashed.Value().salt;
        u.hashIterations = hashed.Value().iterations;
        u.roleId = roleId;
        u.isActive = true;
        auto createRes = userRepo_.CreateUser(u);
        if (createRes.IsError()) {
            return Result<void>::Err(createRes.GetError());
        }
    }

    return Result<void>::Ok();
}

Result<AuthSession> AuthService::Login(const std::string& username, const std::string& password) {
    if (username.empty() || password.empty()) {
        return Result<AuthSession>::Err(ErrorCode::InvalidArgument,
                                        "Username and password are required.");
    }

    auto userRes = userRepo_.FindByUsername(username);
    if (userRes.IsError()) {
        auditService_.Record(0, username, "AUTH", "LOGIN_FAILED", username,
                             "{\"reason\":\"unknown_user\"}");
        return Result<AuthSession>::Err(ErrorCode::Unauthorized, "Invalid username or password.");
    }

    const UserAccount user = userRes.Value();
    if (!user.isActive) {
        auditService_.Record(user.userId, user.username, "AUTH", "LOGIN_DENIED", user.username,
                             "{\"reason\":\"inactive\"}");
        return Result<AuthSession>::Err(ErrorCode::Forbidden, "Account is disabled.");
    }

    const std::int64_t nowMs = NowEpochMs();
    const std::string nowUtc = FormatUtcIso8601(nowMs);
    // ISO-8601 UTC strings compare lexicographically.
    if (!user.lockedUntilUtc.empty() && user.lockedUntilUtc > nowUtc) {
        auditService_.Record(user.userId, user.username, "AUTH", "LOGIN_LOCKED", user.username);
        return Result<AuthSession>::Err(
            ErrorCode::AccountLocked,
            "Account is temporarily locked until " + user.lockedUntilUtc);
    }

    int maxAttempts = 5;
    int lockMins = 15;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        maxAttempts = maxFailedAttempts_;
        lockMins = lockoutMinutes_;
    }

    if (!hasher_.VerifyPassword(password, user.passwordHash, user.passwordSalt, user.hashIterations)) {
        const int nextAttempts = user.failedAttempts + 1;
        std::string lockUntil;
        if (nextAttempts >= maxAttempts) {
            lockUntil = FormatUtcIso8601(nowMs + static_cast<std::int64_t>(lockMins) * 60000LL);
        }
        userRepo_.RecordLoginAttempt(user.userId, false, nextAttempts, lockUntil, std::string());
        auditService_.Record(user.userId, user.username, "AUTH", "LOGIN_FAILED", user.username,
                             "{\"attempts\":" + std::to_string(nextAttempts) + "}");
        if (!lockUntil.empty()) {
            return Result<AuthSession>::Err(
                ErrorCode::AccountLocked,
                "Too many failed attempts. Account locked until " + lockUntil);
        }
        return Result<AuthSession>::Err(ErrorCode::Unauthorized, "Invalid username or password.");
    }

    userRepo_.RecordLoginAttempt(user.userId, true, 0, std::string(), nowUtc);

    AuthSession newSession;
    newSession.authenticated = true;
    newSession.userId = user.userId;
    newSession.username = user.username;
    newSession.displayName = user.displayName;
    newSession.roleName = user.roleName;
    newSession.permissions = user.permissions;
    newSession.loginAtUtc = nowUtc;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        session_ = newSession;
    }

    auditService_.Record(newSession.userId, newSession.username, "AUTH", "LOGIN_SUCCESS",
                         newSession.username);
    PublishSessionChanged(newSession);
    return Result<AuthSession>::Ok(newSession);
}

void AuthService::Logout() {
    AuthSession prev;
    AuthSession cleared;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        prev = session_;
        session_ = cleared;
    }
    if (prev.authenticated) {
        auditService_.Record(prev.userId, prev.username, "AUTH", "LOGOUT", prev.username);
        PublishSessionChanged(cleared);
    }
}

AuthSession AuthService::GetCurrentSession() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return session_;
}

bool AuthService::IsAuthenticated() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return session_.authenticated;
}

bool AuthService::HasPermission(const std::string& permissionKey) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return session_.HasPermission(permissionKey);
}

Result<void> AuthService::RequirePermission(const std::string& permissionKey) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!session_.authenticated) {
        return Result<void>::Err(ErrorCode::Unauthorized, "Authentication required.");
    }
    if (!session_.HasPermission(permissionKey)) {
        return Result<void>::Err(
            ErrorCode::Forbidden,
            "Permission denied: requires " + permissionKey,
            session_.roleName);
    }
    return Result<void>::Ok();
}

Result<std::int64_t> AuthService::CreateUser(const std::string& username,
                                             const std::string& displayName,
                                             const std::string& plaintextPassword,
                                             const std::string& roleName) {
    auto perm = RequirePermission(kUserAdmin);
    if (perm.IsError()) {
        return Result<std::int64_t>::Err(perm.GetError());
    }
    if (username.empty() || plaintextPassword.size() < 6U) {
        return Result<std::int64_t>::Err(
            ErrorCode::InvalidArgument,
            "Username required and password must be at least 6 characters.");
    }

    auto rolesRes = userRepo_.FindAllRoles();
    if (rolesRes.IsError()) {
        return Result<std::int64_t>::Err(rolesRes.GetError());
    }
    std::int64_t roleId = 0;
    for (std::size_t i = 0U; i < rolesRes.Value().size(); ++i) {
        if (rolesRes.Value()[i].name == roleName) {
            roleId = rolesRes.Value()[i].roleId;
            break;
        }
    }
    if (roleId == 0) {
        return Result<std::int64_t>::Err(ErrorCode::NotFound, "Role not found.", roleName);
    }

    auto hashed = hasher_.HashPassword(plaintextPassword);
    if (hashed.IsError()) {
        return Result<std::int64_t>::Err(hashed.GetError());
    }

    UserAccount u;
    u.username = username;
    u.displayName = displayName.empty() ? username : displayName;
    u.passwordHash = hashed.Value().hash;
    u.passwordSalt = hashed.Value().salt;
    u.hashIterations = hashed.Value().iterations;
    u.roleId = roleId;
    u.isActive = true;

    auto idRes = userRepo_.CreateUser(u);
    if (idRes.IsOk()) {
        const AuthSession s = GetCurrentSession();
        auditService_.Record(s.userId, s.username, "AUTH", "USER_CREATED", username,
                             "{\"role\":\"" + roleName + "\"}");
    }
    return idRes;
}

Result<void> AuthService::SetUserActive(std::int64_t userId, bool active) {
    auto perm = RequirePermission(kUserAdmin);
    if (perm.IsError()) {
        return perm;
    }
    auto uRes = userRepo_.FindById(userId);
    if (uRes.IsError()) {
        return Result<void>::Err(uRes.GetError());
    }
    UserAccount u = uRes.TakeValue();
    u.isActive = active;
    auto upd = userRepo_.UpdateUser(u);
    if (upd.IsOk()) {
        const AuthSession s = GetCurrentSession();
        auditService_.Record(s.userId, s.username, "AUTH",
                             active ? "USER_ENABLED" : "USER_DISABLED", u.username);
    }
    return upd;
}

Result<std::vector<UserAccount>> AuthService::ListUsers() const {
    auto perm = RequirePermission(kUserAdmin);
    if (perm.IsError()) {
        return Result<std::vector<UserAccount>>::Err(perm.GetError());
    }
    return userRepo_.FindAllUsers();
}

Result<std::vector<Role>> AuthService::ListRoles() const {
    return userRepo_.FindAllRoles();
}

void AuthService::PublishSessionChanged(const AuthSession& session) {
    auto payload = std::make_shared<AuthSession>(session);
    eventBus_.Publish(DomainEvent::Create(
        DomainEventType::AuthSessionChanged, payload, NowEpochMs()));
}

}  // namespace app
}  // namespace idms
