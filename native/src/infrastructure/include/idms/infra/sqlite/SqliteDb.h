#ifndef IDMS_INFRA_SQLITE_DB_H_
#define IDMS_INFRA_SQLITE_DB_H_

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <sqlite3.h>

#include "idms/core/Compat.h"
#include "idms/core/Error.h"

namespace idms {
namespace infra {

struct SqliteDbDeleter {
    void operator()(sqlite3* db) const noexcept {
        if (db != nullptr) {
            sqlite3_close_v2(db);
        }
    }
};

struct SqliteStmtDeleter {
    void operator()(sqlite3_stmt* stmt) const noexcept {
        if (stmt != nullptr) {
            sqlite3_finalize(stmt);
        }
    }
};

// ---------------------------------------------------------------------------
// RAII move-only prepared statement wrapper (100% parameterized queries).
// ---------------------------------------------------------------------------
class SqliteStatement : public idms::core::NonCopyable {
public:
    SqliteStatement() noexcept = default;
    explicit SqliteStatement(sqlite3_stmt* stmt) noexcept : stmt_(stmt) {}

    SqliteStatement(SqliteStatement&& other) noexcept = default;
    SqliteStatement& operator=(SqliteStatement&& other) noexcept = default;

    sqlite3_stmt* Get() const noexcept { return stmt_.get(); }
    explicit operator bool() const noexcept { return stmt_ != nullptr; }

    void BindNull(int index);
    void BindInt(int index, int value);
    void BindInt64(int index, std::int64_t value);
    void BindDouble(int index, double value);
    void BindText(int index, const std::string& value);
    void BindBlob(int index, const std::vector<std::uint8_t>& data);

    // Returns true if SQLITE_ROW, false if SQLITE_DONE. Throws PersistenceException otherwise.
    bool Step();
    void Reset();
    void ClearBindings();

    bool ColumnIsNull(int col) const noexcept;
    int ColumnInt(int col) const noexcept;
    std::int64_t ColumnInt64(int col) const noexcept;
    double ColumnDouble(int col) const noexcept;
    std::string ColumnText(int col) const;
    std::vector<std::uint8_t> ColumnBlob(int col) const;

private:
    void ThrowLastError(int rc, const char* op) const;
    std::unique_ptr<sqlite3_stmt, SqliteStmtDeleter> stmt_;
};

class SqliteDatabase;

// ---------------------------------------------------------------------------
// RAII Transaction guard. Rolls back automatically if Commit() is not called.
// ---------------------------------------------------------------------------
class SqliteTransaction : public idms::core::NonCopyable {
public:
    explicit SqliteTransaction(SqliteDatabase& db);
    SqliteTransaction(SqliteTransaction&& other) noexcept;
    ~SqliteTransaction() noexcept;

    void Commit();
    void Rollback() noexcept;

private:
    SqliteDatabase* db_;
    bool active_;
};

// ---------------------------------------------------------------------------
// Thread-safe SQLite3 connection manager configured with WAL & foreign keys.
// ---------------------------------------------------------------------------
class SqliteDatabase : public idms::core::NonMovable {
public:
    SqliteDatabase();
    ~SqliteDatabase() noexcept = default;

    idms::core::Result<void> Open(const std::string& filePath);
    void Close() noexcept;
    bool IsOpen() const noexcept;
    bool IsInMemory() const noexcept;

    // Must be called while holding db.Mutex() (e.g. via LockGuard) for multi-step tx.
    std::mutex& Mutex() const noexcept { return mutex_; }

    void ExecuteRaw(const std::string& sql);
    SqliteStatement Prepare(const std::string& sql) const;

    std::int64_t LastInsertRowId() const noexcept;
    int Changes() const noexcept;
    std::string LastErrorMessage() const;

private:
    mutable std::mutex mutex_;
    std::unique_ptr<sqlite3, SqliteDbDeleter> db_;
    bool isInMemory_;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_SQLITE_DB_H_
