#include "idms/infra/sqlite/SqliteDb.h"

#include <cstring>

namespace idms {
namespace infra {

using idms::core::ErrorCode;
using idms::core::PersistenceException;
using idms::core::Result;

// ---------------------------------------------------------------------------
// SqliteStatement
// ---------------------------------------------------------------------------
void SqliteStatement::ThrowLastError(int rc, const char* op) const {
    const char* msg = "SQLite statement error";
    if (stmt_ != nullptr) {
        sqlite3* db = sqlite3_db_handle(stmt_.get());
        if (db != nullptr) {
            const char* err = sqlite3_errmsg(db);
            if (err != nullptr) {
                msg = err;
            }
        }
    }
    throw PersistenceException(
        std::string(op) + " failed (rc=" + std::to_string(rc) + "): " + msg);
}

void SqliteStatement::BindNull(int index) {
    const int rc = sqlite3_bind_null(stmt_.get(), index);
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_bind_null");
    }
}

void SqliteStatement::BindInt(int index, int value) {
    const int rc = sqlite3_bind_int(stmt_.get(), index, value);
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_bind_int");
    }
}

void SqliteStatement::BindInt64(int index, std::int64_t value) {
    const int rc = sqlite3_bind_int64(stmt_.get(), index, static_cast<sqlite3_int64>(value));
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_bind_int64");
    }
}

void SqliteStatement::BindDouble(int index, double value) {
    const int rc = sqlite3_bind_double(stmt_.get(), index, value);
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_bind_double");
    }
}

void SqliteStatement::BindText(int index, const std::string& value) {
    const int rc = sqlite3_bind_text(
        stmt_.get(),
        index,
        value.c_str(),
        static_cast<int>(value.size()),
        SQLITE_TRANSIENT);
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_bind_text");
    }
}

void SqliteStatement::BindBlob(int index, const std::vector<std::uint8_t>& data) {
    const void* ptr = data.empty() ? nullptr : static_cast<const void*>(data.data());
    const int rc = sqlite3_bind_blob(
        stmt_.get(),
        index,
        ptr,
        static_cast<int>(data.size()),
        SQLITE_TRANSIENT);
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_bind_blob");
    }
}

bool SqliteStatement::Step() {
    const int rc = sqlite3_step(stmt_.get());
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    ThrowLastError(rc, "sqlite3_step");
    return false;
}

void SqliteStatement::Reset() {
    const int rc = sqlite3_reset(stmt_.get());
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_reset");
    }
}

void SqliteStatement::ClearBindings() {
    const int rc = sqlite3_clear_bindings(stmt_.get());
    if (rc != SQLITE_OK) {
        ThrowLastError(rc, "sqlite3_clear_bindings");
    }
}

bool SqliteStatement::ColumnIsNull(int col) const noexcept {
    return sqlite3_column_type(stmt_.get(), col) == SQLITE_NULL;
}

int SqliteStatement::ColumnInt(int col) const noexcept {
    return sqlite3_column_int(stmt_.get(), col);
}

std::int64_t SqliteStatement::ColumnInt64(int col) const noexcept {
    return static_cast<std::int64_t>(sqlite3_column_int64(stmt_.get(), col));
}

double SqliteStatement::ColumnDouble(int col) const noexcept {
    return sqlite3_column_double(stmt_.get(), col);
}

std::string SqliteStatement::ColumnText(int col) const {
    const unsigned char* text = sqlite3_column_text(stmt_.get(), col);
    if (text == nullptr) {
        return std::string();
    }
    const int bytes = sqlite3_column_bytes(stmt_.get(), col);
    return std::string(reinterpret_cast<const char*>(text), static_cast<std::size_t>(bytes));
}

std::vector<std::uint8_t> SqliteStatement::ColumnBlob(int col) const {
    const void* ptr = sqlite3_column_blob(stmt_.get(), col);
    const int bytes = sqlite3_column_bytes(stmt_.get(), col);
    if (ptr == nullptr || bytes <= 0) {
        return std::vector<std::uint8_t>();
    }
    const std::uint8_t* begin = static_cast<const std::uint8_t*>(ptr);
    return std::vector<std::uint8_t>(begin, begin + bytes);
}

// ---------------------------------------------------------------------------
// SqliteTransaction (caller must hold SqliteDatabase::Mutex())
// ---------------------------------------------------------------------------
SqliteTransaction::SqliteTransaction(SqliteDatabase& db)
    : db_(&db), active_(false) {
    db_->ExecuteRaw("BEGIN IMMEDIATE;");
    active_ = true;
}

SqliteTransaction::SqliteTransaction(SqliteTransaction&& other) noexcept
    : db_(other.db_), active_(other.active_) {
    other.db_ = nullptr;
    other.active_ = false;
}

SqliteTransaction::~SqliteTransaction() noexcept {
    if (active_) {
        Rollback();
    }
}

void SqliteTransaction::Commit() {
    if (!active_ || db_ == nullptr) {
        return;
    }
    db_->ExecuteRaw("COMMIT;");
    active_ = false;
}

void SqliteTransaction::Rollback() noexcept {
    if (!active_ || db_ == nullptr) {
        return;
    }
    try {
        db_->ExecuteRaw("ROLLBACK;");
    } catch (...) {
        // Destructors must never throw.
    }
    active_ = false;
}

// ---------------------------------------------------------------------------
// SqliteDatabase
// ---------------------------------------------------------------------------
SqliteDatabase::SqliteDatabase() : db_(), isInMemory_(false) {}

Result<void> SqliteDatabase::Open(const std::string& filePath) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (filePath.empty()) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "SQLite path cannot be empty.");
    }

    sqlite3* raw = nullptr;
    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    const int rc = sqlite3_open_v2(filePath.c_str(), &raw, flags, nullptr);
    std::unique_ptr<sqlite3, SqliteDbDeleter> handle(raw);
    if (rc != SQLITE_OK) {
        const std::string err = (raw != nullptr) ? sqlite3_errmsg(raw) : "sqlite3_open_v2 failed";
        return Result<void>::Err(ErrorCode::PersistenceError, err, filePath);
    }

    db_ = std::move(handle);
    isInMemory_ = (filePath == ":memory:");

    try {
        ExecuteRaw("PRAGMA foreign_keys = ON;");
        ExecuteRaw("PRAGMA busy_timeout = 5000;");
        if (!isInMemory_) {
            ExecuteRaw("PRAGMA journal_mode = WAL;");
            ExecuteRaw("PRAGMA synchronous = NORMAL;");
        }
    } catch (const PersistenceException& ex) {
        db_.reset();
        return Result<void>::Err(ex.GetError());
    }
    return Result<void>::Ok();
}

void SqliteDatabase::Close() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    db_.reset();
    isInMemory_ = false;
}

bool SqliteDatabase::IsOpen() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return db_ != nullptr;
}

bool SqliteDatabase::IsInMemory() const noexcept {
    return isInMemory_;
}

void SqliteDatabase::ExecuteRaw(const std::string& sql) {
    if (!db_) {
        throw PersistenceException("SQLite database is not open.");
    }
    char* errMsg = nullptr;
    const int rc = sqlite3_exec(db_.get(), sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string message = (errMsg != nullptr) ? errMsg : sqlite3_errmsg(db_.get());
        if (errMsg != nullptr) {
            sqlite3_free(errMsg);
        }
        throw PersistenceException("SQL exec failed: " + message, sql.substr(0, 120));
    }
}

SqliteStatement SqliteDatabase::Prepare(const std::string& sql) const {
    if (!db_) {
        throw PersistenceException("SQLite database is not open.");
    }
    sqlite3_stmt* raw = nullptr;
    const int rc = sqlite3_prepare_v2(
        db_.get(),
        sql.c_str(),
        static_cast<int>(sql.size()),
        &raw,
        nullptr);
    if (rc != SQLITE_OK || raw == nullptr) {
        throw PersistenceException(
            std::string("SQL prepare failed: ") + sqlite3_errmsg(db_.get()),
            sql.substr(0, 120));
    }
    return SqliteStatement(raw);
}

std::int64_t SqliteDatabase::LastInsertRowId() const noexcept {
    return db_ ? static_cast<std::int64_t>(sqlite3_last_insert_rowid(db_.get())) : 0;
}

int SqliteDatabase::Changes() const noexcept {
    return db_ ? sqlite3_changes(db_.get()) : 0;
}

std::string SqliteDatabase::LastErrorMessage() const {
    return db_ ? std::string(sqlite3_errmsg(db_.get())) : std::string("Database closed");
}

}  // namespace infra
}  // namespace idms
