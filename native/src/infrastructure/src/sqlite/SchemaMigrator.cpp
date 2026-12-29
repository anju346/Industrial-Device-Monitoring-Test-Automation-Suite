#include "idms/infra/sqlite/SchemaMigrator.h"

#include <mutex>
#include <string>

#include "idms/core/TimeUtils.h"
#include "idms/domain/Entities.h"

namespace idms {
namespace infra {

using idms::core::FormatUtcIso8601;
using idms::core::NowEpochMs;
using idms::core::PersistenceException;
using idms::core::Result;

namespace {

const char* const kSchemaV1Sql =
    "CREATE TABLE IF NOT EXISTS schema_migrations ("
    "    version         INTEGER PRIMARY KEY,"
    "    applied_at_utc  TEXT    NOT NULL,"
    "    description     TEXT    NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS roles ("
    "    role_id         INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    name            TEXT    NOT NULL UNIQUE,"
    "    description     TEXT    NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS role_permissions ("
    "    role_id         INTEGER NOT NULL REFERENCES roles(role_id) ON DELETE CASCADE,"
    "    permission_key  TEXT    NOT NULL,"
    "    PRIMARY KEY (role_id, permission_key)"
    ");"
    "CREATE TABLE IF NOT EXISTS users ("
    "    user_id          INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    username         TEXT    NOT NULL UNIQUE COLLATE NOCASE,"
    "    display_name     TEXT    NOT NULL,"
    "    password_hash    BLOB    NOT NULL,"
    "    password_salt    BLOB    NOT NULL,"
    "    hash_iterations  INTEGER NOT NULL DEFAULT 100000,"
    "    role_id          INTEGER NOT NULL REFERENCES roles(role_id),"
    "    is_active        INTEGER NOT NULL DEFAULT 1 CHECK (is_active IN (0,1)),"
    "    failed_attempts  INTEGER NOT NULL DEFAULT 0,"
    "    locked_until_utc TEXT,"
    "    last_login_utc   TEXT,"
    "    created_at_utc   TEXT    NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS devices ("
    "    device_id        TEXT    PRIMARY KEY,"
    "    name             TEXT    NOT NULL,"
    "    protocol_type    TEXT    NOT NULL CHECK (protocol_type IN ('MODBUS_TCP','SCPI_TCP','ANALOG_PLC')),"
    "    endpoint         TEXT    NOT NULL,"
    "    is_simulated     INTEGER NOT NULL DEFAULT 1 CHECK (is_simulated IN (0,1)),"
    "    poll_interval_ms INTEGER NOT NULL DEFAULT 500 CHECK (poll_interval_ms >= 50),"
    "    poll_strategy    TEXT    NOT NULL DEFAULT 'FIXED',"
    "    enabled          INTEGER NOT NULL DEFAULT 1 CHECK (enabled IN (0,1)),"
    "    location         TEXT    NOT NULL DEFAULT '',"
    "    firmware_ver     TEXT    NOT NULL DEFAULT '',"
    "    metadata_json    TEXT    NOT NULL DEFAULT '{}',"
    "    created_at_utc   TEXT    NOT NULL,"
    "    updated_at_utc   TEXT    NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS device_metrics ("
    "    metric_id        INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    device_id        TEXT    NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,"
    "    metric_key       TEXT    NOT NULL,"
    "    display_name     TEXT    NOT NULL,"
    "    unit             TEXT    NOT NULL,"
    "    min_range        REAL    NOT NULL,"
    "    max_range        REAL    NOT NULL,"
    "    UNIQUE (device_id, metric_key)"
    ");"
    "CREATE TABLE IF NOT EXISTS telemetry_samples ("
    "    sample_id        INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    device_id        TEXT    NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,"
    "    metric_key       TEXT    NOT NULL,"
    "    value            REAL    NOT NULL,"
    "    quality          INTEGER NOT NULL DEFAULT 1,"
    "    timestamp_ms     INTEGER NOT NULL"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_telemetry_dev_metric_ts "
    "    ON telemetry_samples(device_id, metric_key, timestamp_ms DESC);"
    "CREATE INDEX IF NOT EXISTS idx_telemetry_ts "
    "    ON telemetry_samples(timestamp_ms);"
    "CREATE TABLE IF NOT EXISTS alarm_rules ("
    "    rule_id          INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    device_id        TEXT    NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,"
    "    metric_key       TEXT    NOT NULL,"
    "    strategy_type    TEXT    NOT NULL CHECK (strategy_type IN ('HIGH','LOW','RATE_OF_CHANGE','DEADBAND','FLATLINE')),"
    "    severity         TEXT    NOT NULL CHECK (severity IN ('INFO','WARNING','CRITICAL')),"
    "    threshold_val    REAL    NOT NULL,"
    "    hysteresis_val   REAL    NOT NULL DEFAULT 0.0,"
    "    duration_ms      INTEGER NOT NULL DEFAULT 0,"
    "    enabled          INTEGER NOT NULL DEFAULT 1 CHECK (enabled IN (0,1)),"
    "    message_template TEXT    NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS alarms ("
    "    alarm_id         INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    rule_id          INTEGER REFERENCES alarm_rules(rule_id) ON DELETE SET NULL,"
    "    device_id        TEXT    NOT NULL REFERENCES devices(device_id) ON DELETE CASCADE,"
    "    metric_key       TEXT    NOT NULL,"
    "    severity         TEXT    NOT NULL CHECK (severity IN ('INFO','WARNING','CRITICAL')),"
    "    state            TEXT    NOT NULL CHECK (state IN ('ACTIVE','ACKNOWLEDGED','CLEARED')),"
    "    triggered_val    REAL    NOT NULL,"
    "    message          TEXT    NOT NULL,"
    "    raised_at_ms     INTEGER NOT NULL,"
    "    ack_at_ms        INTEGER,"
    "    ack_by_user_id   INTEGER REFERENCES users(user_id),"
    "    ack_note         TEXT    NOT NULL DEFAULT '',"
    "    cleared_at_ms    INTEGER"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_alarms_state_sev_ts "
    "    ON alarms(state, severity, raised_at_ms DESC);"
    "CREATE TABLE IF NOT EXISTS test_sequences ("
    "    sequence_id      TEXT    PRIMARY KEY,"
    "    name             TEXT    NOT NULL,"
    "    description      TEXT    NOT NULL DEFAULT '',"
    "    device_protocol  TEXT    NOT NULL,"
    "    stop_on_fail     INTEGER NOT NULL DEFAULT 1 CHECK (stop_on_fail IN (0,1)),"
    "    version          INTEGER NOT NULL DEFAULT 1,"
    "    created_by       INTEGER REFERENCES users(user_id),"
    "    created_at_utc   TEXT    NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS test_steps ("
    "    step_id          INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    sequence_id      TEXT    NOT NULL REFERENCES test_sequences(sequence_id) ON DELETE CASCADE,"
    "    step_order       INTEGER NOT NULL,"
    "    step_name        TEXT    NOT NULL,"
    "    command_type     TEXT    NOT NULL,"
    "    params_json      TEXT    NOT NULL,"
    "    timeout_ms       INTEGER NOT NULL DEFAULT 5000,"
    "    retry_count      INTEGER NOT NULL DEFAULT 0,"
    "    UNIQUE (sequence_id, step_order)"
    ");"
    "CREATE TABLE IF NOT EXISTS test_runs ("
    "    run_id           TEXT    PRIMARY KEY,"
    "    sequence_id      TEXT    NOT NULL REFERENCES test_sequences(sequence_id),"
    "    device_id        TEXT    NOT NULL REFERENCES devices(device_id),"
    "    triggered_by     INTEGER REFERENCES users(user_id),"
    "    status           TEXT    NOT NULL CHECK (status IN ('QUEUED','RUNNING','PAUSED','ABORTING','PASSED','FAILED','ABORTED')),"
    "    started_at_ms    INTEGER NOT NULL,"
    "    finished_at_ms   INTEGER,"
    "    summary_text     TEXT    NOT NULL DEFAULT '',"
    "    correlation_id   TEXT    NOT NULL"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_test_runs_dev_ts "
    "    ON test_runs(device_id, started_at_ms DESC);"
    "CREATE TABLE IF NOT EXISTS test_step_results ("
    "    result_id        INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    run_id           TEXT    NOT NULL REFERENCES test_runs(run_id) ON DELETE CASCADE,"
    "    step_id          INTEGER REFERENCES test_steps(step_id) ON DELETE SET NULL,"
    "    step_order       INTEGER NOT NULL,"
    "    step_name        TEXT    NOT NULL,"
    "    passed           INTEGER NOT NULL CHECK (passed IN (0,1)),"
    "    measured_val     TEXT    NOT NULL DEFAULT '',"
    "    expected_expr    TEXT    NOT NULL DEFAULT '',"
    "    duration_ms      INTEGER NOT NULL,"
    "    error_message    TEXT    NOT NULL DEFAULT '',"
    "    executed_at_ms   INTEGER NOT NULL"
    ");"
    "CREATE TABLE IF NOT EXISTS audit_logs ("
    "    audit_id         INTEGER PRIMARY KEY AUTOINCREMENT,"
    "    timestamp_ms     INTEGER NOT NULL,"
    "    user_id          INTEGER REFERENCES users(user_id),"
    "    username         TEXT    NOT NULL,"
    "    category         TEXT    NOT NULL,"
    "    action           TEXT    NOT NULL,"
    "    target_id        TEXT    NOT NULL DEFAULT '',"
    "    details_json     TEXT    NOT NULL DEFAULT '{}',"
    "    correlation_id   TEXT    NOT NULL DEFAULT ''"
    ");"
    "CREATE INDEX IF NOT EXISTS idx_audit_ts ON audit_logs(timestamp_ms DESC);"
    "CREATE TABLE IF NOT EXISTS app_settings ("
    "    setting_key      TEXT    PRIMARY KEY,"
    "    setting_value    TEXT    NOT NULL,"
    "    value_type       TEXT    NOT NULL CHECK (value_type IN ('STRING','INT','DOUBLE','BOOL','JSON')),"
    "    category         TEXT    NOT NULL,"
    "    description      TEXT    NOT NULL DEFAULT '',"
    "    updated_by       INTEGER REFERENCES users(user_id),"
    "    updated_at_utc   TEXT    NOT NULL"
    ");";

void InsertRolePermission(SqliteDatabase& db, const char* roleName, const char* permKey) {
    SqliteStatement stmt = db.Prepare(
        "INSERT OR IGNORE INTO role_permissions(role_id, permission_key) "
        "SELECT role_id, ? FROM roles WHERE name = ?;");
    stmt.BindText(1, permKey);
    stmt.BindText(2, roleName);
    stmt.Step();
}

void InsertRole(SqliteDatabase& db, const char* name, const char* desc) {
    SqliteStatement stmt = db.Prepare(
        "INSERT OR IGNORE INTO roles(name, description) VALUES(?, ?);");
    stmt.BindText(1, name);
    stmt.BindText(2, desc);
    stmt.Step();
}

void InsertDefaultSetting(SqliteDatabase& db,
                          const char* key,
                          const char* val,
                          const char* type,
                          const char* category,
                          const char* desc,
                          const std::string& nowUtc) {
    SqliteStatement stmt = db.Prepare(
        "INSERT OR IGNORE INTO app_settings("
        "setting_key, setting_value, value_type, category, description, updated_at_utc) "
        "VALUES(?, ?, ?, ?, ?, ?);");
    stmt.BindText(1, key);
    stmt.BindText(2, val);
    stmt.BindText(3, type);
    stmt.BindText(4, category);
    stmt.BindText(5, desc);
    stmt.BindText(6, nowUtc);
    stmt.Step();
}

}  // namespace

Result<int> SchemaMigrator::ApplyMigrations(SqliteDatabase& db) {
    std::lock_guard<std::mutex> lock(db.Mutex());
    try {
        db.ExecuteRaw(
            "CREATE TABLE IF NOT EXISTS schema_migrations ("
            "version INTEGER PRIMARY KEY, applied_at_utc TEXT NOT NULL, description TEXT NOT NULL);");

        int currentVersion = 0;
        {
            SqliteStatement verStmt = db.Prepare(
                "SELECT COALESCE(MAX(version), 0) FROM schema_migrations;");
            if (verStmt.Step()) {
                currentVersion = verStmt.ColumnInt(0);
            }
        }

        if (currentVersion < 1) {
            SqliteTransaction tx(db);
            db.ExecuteRaw(kSchemaV1Sql);

            SqliteStatement rec = db.Prepare(
                "INSERT INTO schema_migrations(version, applied_at_utc, description) "
                "VALUES(1, ?, 'Initial normalized IDMS schema v1');");
            rec.BindText(1, FormatUtcIso8601(NowEpochMs()));
            rec.Step();
            tx.Commit();
            currentVersion = 1;
        }
        return Result<int>::Ok(currentVersion);
    } catch (const PersistenceException& ex) {
        return Result<int>::Err(ex.GetError());
    }
}

Result<void> SchemaMigrator::SeedDefaultMetadata(SqliteDatabase& db) {
    using namespace idms::domain::Permissions;
    std::lock_guard<std::mutex> lock(db.Mutex());
    try {
        SqliteTransaction tx(db);
        const std::string nowUtc = FormatUtcIso8601(NowEpochMs());

        // 4 Enterprise RBAC roles
        InsertRole(db, "Admin", "Full administrative access including users and settings.");
        InsertRole(db, "Engineer", "Manage devices, alarm rules, tests, and fault injection.");
        InsertRole(db, "Operator", "Monitor telemetry, acknowledge alarms, and run approved tests.");
        InsertRole(db, "Viewer", "Read-only dashboard, telemetry, and report visibility.");

        const char* const allPerms[] = {
            kDeviceRead, kDeviceWrite, kDeviceControl, kFaultInject,
            kAlarmAck, kAlarmConfig, kTestRun, kTestEdit,
            kReportExport, kConfigWrite, kUserAdmin
        };
        for (std::size_t i = 0U; i < sizeof(allPerms) / sizeof(allPerms[0]); ++i) {
            InsertRolePermission(db, "Admin", allPerms[i]);
        }

        const char* const engineerPerms[] = {
            kDeviceRead, kDeviceWrite, kDeviceControl, kFaultInject,
            kAlarmAck, kAlarmConfig, kTestRun, kTestEdit, kReportExport
        };
        for (std::size_t i = 0U; i < sizeof(engineerPerms) / sizeof(engineerPerms[0]); ++i) {
            InsertRolePermission(db, "Engineer", engineerPerms[i]);
        }

        const char* const operatorPerms[] = {
            kDeviceRead, kDeviceControl, kAlarmAck, kTestRun, kReportExport
        };
        for (std::size_t i = 0U; i < sizeof(operatorPerms) / sizeof(operatorPerms[0]); ++i) {
            InsertRolePermission(db, "Operator", operatorPerms[i]);
        }

        InsertRolePermission(db, "Viewer", kDeviceRead);

        // Default application configuration settings
        InsertDefaultSetting(db, "polling.default_interval_ms", "500", "INT", "POLLING",
                             "Default telemetry polling period (ms).", nowUtc);
        InsertDefaultSetting(db, "telemetry.batch_size", "200", "INT", "POLLING",
                             "Telemetry writer flush batch size.", nowUtc);
        InsertDefaultSetting(db, "telemetry.flush_interval_ms", "250", "INT", "POLLING",
                             "Telemetry writer periodic flush interval (ms).", nowUtc);
        InsertDefaultSetting(db, "retention.telemetry_days", "30", "INT", "RETENTION",
                             "Days of telemetry history retained before pruning.", nowUtc);
        InsertDefaultSetting(db, "retention.audit_days", "180", "INT", "RETENTION",
                             "Days of audit log history retained before pruning.", nowUtc);
        InsertDefaultSetting(db, "logging.min_level", "INFO", "STRING", "LOGGING",
                             "Minimum async logger severity level.", nowUtc);
        InsertDefaultSetting(db, "security.max_failed_logins", "5", "INT", "SECURITY",
                             "Consecutive failed logins before lockout.", nowUtc);
        InsertDefaultSetting(db, "security.lockout_minutes", "15", "INT", "SECURITY",
                             "Account lockout duration after max failed attempts.", nowUtc);

        tx.Commit();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

}  // namespace infra
}  // namespace idms
