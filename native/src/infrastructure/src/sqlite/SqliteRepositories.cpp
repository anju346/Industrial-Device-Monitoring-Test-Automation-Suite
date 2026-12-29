#include "idms/infra/sqlite/SqliteRepositories.h"

#include <mutex>

#include "idms/core/TimeUtils.h"

namespace idms {
namespace infra {

using namespace idms::domain;
using idms::core::ErrorCode;
using idms::core::FormatUtcIso8601;
using idms::core::NowEpochMs;
using idms::core::PersistenceException;
using idms::core::Result;

namespace {

void BindOptionalInt64(SqliteStatement& stmt, int index, std::int64_t value) {
    if (value <= 0) {
        stmt.BindNull(index);
    } else {
        stmt.BindInt64(index, value);
    }
}

void BindOptionalText(SqliteStatement& stmt, int index, const std::string& value) {
    if (value.empty()) {
        stmt.BindNull(index);
    } else {
        stmt.BindText(index, value);
    }
}

AlarmRule MapAlarmRuleRow(SqliteStatement& stmt) {
    AlarmRule r;
    r.ruleId = stmt.ColumnInt64(0);
    r.deviceId = stmt.ColumnText(1);
    r.metricKey = stmt.ColumnText(2);
    ParseAlarmStrategyType(stmt.ColumnText(3), r.strategyType);
    ParseAlarmSeverity(stmt.ColumnText(4), r.severity);
    r.thresholdVal = stmt.ColumnDouble(5);
    r.hysteresisVal = stmt.ColumnDouble(6);
    r.durationMs = stmt.ColumnInt64(7);
    r.enabled = (stmt.ColumnInt(8) != 0);
    r.messageTemplate = stmt.ColumnText(9);
    return r;
}

AppSetting MapSettingRow(SqliteStatement& stmt) {
    AppSetting s;
    s.key = stmt.ColumnText(0);
    s.value = stmt.ColumnText(1);
    s.valueType = stmt.ColumnText(2);
    s.category = stmt.ColumnText(3);
    s.description = stmt.ColumnText(4);
    s.updatedByUserId = stmt.ColumnIsNull(5) ? 0 : stmt.ColumnInt64(5);
    s.updatedAtUtc = stmt.ColumnText(6);
    return s;
}

}  // namespace

// ===========================================================================
// SqliteDeviceRepository
// ===========================================================================
SqliteDeviceRepository::SqliteDeviceRepository(SqliteDatabase& db) : db_(db) {}

std::vector<DeviceMetricDef> SqliteDeviceRepository::LoadMetricsLocked(
    const std::string& deviceId) const {
    SqliteStatement stmt = db_.Prepare(
        "SELECT metric_id, device_id, metric_key, display_name, unit, min_range, max_range "
        "FROM device_metrics WHERE device_id = ? ORDER BY metric_key ASC;");
    stmt.BindText(1, deviceId);

    std::vector<DeviceMetricDef> list;
    while (stmt.Step()) {
        DeviceMetricDef m;
        m.metricId = stmt.ColumnInt64(0);
        m.deviceId = stmt.ColumnText(1);
        m.metricKey = stmt.ColumnText(2);
        m.displayName = stmt.ColumnText(3);
        m.unit = stmt.ColumnText(4);
        m.minRange = stmt.ColumnDouble(5);
        m.maxRange = stmt.ColumnDouble(6);
        list.push_back(m);
    }
    return list;
}

Result<void> SqliteDeviceRepository::Save(const Device& device) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteTransaction tx(db_);
        const std::string nowUtc = FormatUtcIso8601(NowEpochMs());
        const std::string createdUtc = device.createdAtUtc.empty() ? nowUtc : device.createdAtUtc;

        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO devices("
            "device_id, name, protocol_type, endpoint, is_simulated, poll_interval_ms, "
            "poll_strategy, enabled, location, firmware_ver, metadata_json, "
            "created_at_utc, updated_at_utc) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT(device_id) DO UPDATE SET "
            "name=excluded.name, protocol_type=excluded.protocol_type, "
            "endpoint=excluded.endpoint, is_simulated=excluded.is_simulated, "
            "poll_interval_ms=excluded.poll_interval_ms, poll_strategy=excluded.poll_strategy, "
            "enabled=excluded.enabled, location=excluded.location, "
            "firmware_ver=excluded.firmware_ver, metadata_json=excluded.metadata_json, "
            "updated_at_utc=excluded.updated_at_utc;");
        stmt.BindText(1, device.deviceId);
        stmt.BindText(2, device.name);
        stmt.BindText(3, ProtocolTypeToString(device.protocolType));
        stmt.BindText(4, device.endpoint);
        stmt.BindInt(5, device.isSimulated ? 1 : 0);
        stmt.BindInt(6, device.pollIntervalMs);
        stmt.BindText(7, device.pollStrategy);
        stmt.BindInt(8, device.enabled ? 1 : 0);
        stmt.BindText(9, device.location);
        stmt.BindText(10, device.firmwareVersion);
        stmt.BindText(11, device.metadataJson.empty() ? "{}" : device.metadataJson);
        stmt.BindText(12, createdUtc);
        stmt.BindText(13, nowUtc);
        stmt.Step();

        if (!device.metrics.empty()) {
            SqliteStatement del = db_.Prepare("DELETE FROM device_metrics WHERE device_id = ?;");
            del.BindText(1, device.deviceId);
            del.Step();

            SqliteStatement ins = db_.Prepare(
                "INSERT INTO device_metrics("
                "device_id, metric_key, display_name, unit, min_range, max_range) "
                "VALUES(?, ?, ?, ?, ?, ?);");
            for (std::size_t i = 0U; i < device.metrics.size(); ++i) {
                const DeviceMetricDef& m = device.metrics[i];
                ins.Reset();
                ins.ClearBindings();
                ins.BindText(1, device.deviceId);
                ins.BindText(2, m.metricKey);
                ins.BindText(3, m.displayName);
                ins.BindText(4, m.unit);
                ins.BindDouble(5, m.minRange);
                ins.BindDouble(6, m.maxRange);
                ins.Step();
            }
        }
        tx.Commit();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<void> SqliteDeviceRepository::Delete(const std::string& deviceId) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare("DELETE FROM devices WHERE device_id = ?;");
        stmt.BindText(1, deviceId);
        stmt.Step();
        if (db_.Changes() == 0) {
            return Result<void>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<Device> SqliteDeviceRepository::FindById(const std::string& deviceId) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT device_id, name, protocol_type, endpoint, is_simulated, poll_interval_ms, "
            "poll_strategy, enabled, location, firmware_ver, metadata_json, "
            "created_at_utc, updated_at_utc FROM devices WHERE device_id = ?;");
        stmt.BindText(1, deviceId);
        if (!stmt.Step()) {
            return Result<Device>::Err(ErrorCode::NotFound, "Device not found.", deviceId);
        }
        Device d;
        d.deviceId = stmt.ColumnText(0);
        d.name = stmt.ColumnText(1);
        ParseProtocolType(stmt.ColumnText(2), d.protocolType);
        d.endpoint = stmt.ColumnText(3);
        d.isSimulated = (stmt.ColumnInt(4) != 0);
        d.pollIntervalMs = stmt.ColumnInt(5);
        d.pollStrategy = stmt.ColumnText(6);
        d.enabled = (stmt.ColumnInt(7) != 0);
        d.location = stmt.ColumnText(8);
        d.firmwareVersion = stmt.ColumnText(9);
        d.metadataJson = stmt.ColumnText(10);
        d.createdAtUtc = stmt.ColumnText(11);
        d.updatedAtUtc = stmt.ColumnText(12);
        d.metrics = LoadMetricsLocked(d.deviceId);
        return Result<Device>::Ok(d);
    } catch (const PersistenceException& ex) {
        return Result<Device>::Err(ex.GetError());
    }
}

Result<std::vector<Device>> SqliteDeviceRepository::FindAll() const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT device_id, name, protocol_type, endpoint, is_simulated, poll_interval_ms, "
            "poll_strategy, enabled, location, firmware_ver, metadata_json, "
            "created_at_utc, updated_at_utc FROM devices ORDER BY name ASC;");
        std::vector<Device> devices;
        while (stmt.Step()) {
            Device d;
            d.deviceId = stmt.ColumnText(0);
            d.name = stmt.ColumnText(1);
            ParseProtocolType(stmt.ColumnText(2), d.protocolType);
            d.endpoint = stmt.ColumnText(3);
            d.isSimulated = (stmt.ColumnInt(4) != 0);
            d.pollIntervalMs = stmt.ColumnInt(5);
            d.pollStrategy = stmt.ColumnText(6);
            d.enabled = (stmt.ColumnInt(7) != 0);
            d.location = stmt.ColumnText(8);
            d.firmwareVersion = stmt.ColumnText(9);
            d.metadataJson = stmt.ColumnText(10);
            d.createdAtUtc = stmt.ColumnText(11);
            d.updatedAtUtc = stmt.ColumnText(12);
            devices.push_back(d);
        }
        for (std::size_t i = 0U; i < devices.size(); ++i) {
            devices[i].metrics = LoadMetricsLocked(devices[i].deviceId);
        }
        return Result<std::vector<Device>>::Ok(std::move(devices));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<Device>>::Err(ex.GetError());
    }
}

Result<void> SqliteDeviceRepository::SaveMetricDefs(
    const std::string& deviceId,
    const std::vector<DeviceMetricDef>& metrics) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteTransaction tx(db_);
        SqliteStatement del = db_.Prepare("DELETE FROM device_metrics WHERE device_id = ?;");
        del.BindText(1, deviceId);
        del.Step();

        SqliteStatement ins = db_.Prepare(
            "INSERT INTO device_metrics("
            "device_id, metric_key, display_name, unit, min_range, max_range) "
            "VALUES(?, ?, ?, ?, ?, ?);");
        for (std::size_t i = 0U; i < metrics.size(); ++i) {
            const DeviceMetricDef& m = metrics[i];
            ins.Reset();
            ins.ClearBindings();
            ins.BindText(1, deviceId);
            ins.BindText(2, m.metricKey);
            ins.BindText(3, m.displayName);
            ins.BindText(4, m.unit);
            ins.BindDouble(5, m.minRange);
            ins.BindDouble(6, m.maxRange);
            ins.Step();
        }
        tx.Commit();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteTelemetryRepository
// ===========================================================================
SqliteTelemetryRepository::SqliteTelemetryRepository(SqliteDatabase& db) : db_(db) {}

Result<void> SqliteTelemetryRepository::InsertBatch(const std::vector<TelemetrySample>& batch) {
    if (batch.empty()) {
        return Result<void>::Ok();
    }
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteTransaction tx(db_);
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO telemetry_samples(device_id, metric_key, value, quality, timestamp_ms) "
            "VALUES(?, ?, ?, ?, ?);");
        for (std::size_t i = 0U; i < batch.size(); ++i) {
            const TelemetrySample& s = batch[i];
            stmt.Reset();
            stmt.ClearBindings();
            stmt.BindText(1, s.deviceId);
            stmt.BindText(2, s.metricKey);
            stmt.BindDouble(3, s.value);
            stmt.BindInt(4, static_cast<int>(s.quality));
            stmt.BindInt64(5, s.timestampMs);
            stmt.Step();
        }
        tx.Commit();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<std::vector<TelemetrySample>> SqliteTelemetryRepository::QueryRange(
    const std::string& deviceId,
    const std::string& metricKey,
    std::int64_t fromEpochMs,
    std::int64_t toEpochMs,
    std::size_t maxRows) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT sample_id, device_id, metric_key, value, quality, timestamp_ms "
            "FROM telemetry_samples "
            "WHERE device_id = ? AND metric_key = ? AND timestamp_ms BETWEEN ? AND ? "
            "ORDER BY timestamp_ms DESC LIMIT ?;");
        stmt.BindText(1, deviceId);
        stmt.BindText(2, metricKey);
        stmt.BindInt64(3, fromEpochMs);
        stmt.BindInt64(4, toEpochMs);
        stmt.BindInt64(5, static_cast<std::int64_t>(maxRows == 0U ? 500U : maxRows));

        std::vector<TelemetrySample> out;
        while (stmt.Step()) {
            TelemetrySample s;
            s.sampleId = stmt.ColumnInt64(0);
            s.deviceId = stmt.ColumnText(1);
            s.metricKey = stmt.ColumnText(2);
            s.value = stmt.ColumnDouble(3);
            s.quality = static_cast<SampleQuality>(stmt.ColumnInt(4));
            s.timestampMs = stmt.ColumnInt64(5);
            out.push_back(s);
        }
        return Result<std::vector<TelemetrySample>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<TelemetrySample>>::Err(ex.GetError());
    }
}

Result<MetricStatsSummary> SqliteTelemetryRepository::ComputeStats(
    const std::string& deviceId,
    const std::string& metricKey,
    std::int64_t fromEpochMs,
    std::int64_t toEpochMs) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT COUNT(*), COALESCE(MIN(value), 0), COALESCE(MAX(value), 0), "
            "COALESCE(AVG(value), 0) FROM telemetry_samples "
            "WHERE device_id = ? AND metric_key = ? AND timestamp_ms BETWEEN ? AND ?;");
        stmt.BindText(1, deviceId);
        stmt.BindText(2, metricKey);
        stmt.BindInt64(3, fromEpochMs);
        stmt.BindInt64(4, toEpochMs);

        MetricStatsSummary summary;
        summary.deviceId = deviceId;
        summary.metricKey = metricKey;
        if (stmt.Step()) {
            summary.sampleCount = stmt.ColumnInt64(0);
            summary.minVal = stmt.ColumnDouble(1);
            summary.maxVal = stmt.ColumnDouble(2);
            summary.avgVal = stmt.ColumnDouble(3);
        }
        return Result<MetricStatsSummary>::Ok(summary);
    } catch (const PersistenceException& ex) {
        return Result<MetricStatsSummary>::Err(ex.GetError());
    }
}

Result<std::int64_t> SqliteTelemetryRepository::PruneOlderThan(std::int64_t cutoffEpochMs) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "DELETE FROM telemetry_samples WHERE timestamp_ms < ?;");
        stmt.BindInt64(1, cutoffEpochMs);
        stmt.Step();
        return Result<std::int64_t>::Ok(static_cast<std::int64_t>(db_.Changes()));
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteAlarmRepository
// ===========================================================================
SqliteAlarmRepository::SqliteAlarmRepository(SqliteDatabase& db) : db_(db) {}

Result<std::int64_t> SqliteAlarmRepository::SaveRule(const AlarmRule& rule) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        if (rule.ruleId <= 0) {
            SqliteStatement stmt = db_.Prepare(
                "INSERT INTO alarm_rules("
                "device_id, metric_key, strategy_type, severity, threshold_val, "
                "hysteresis_val, duration_ms, enabled, message_template) "
                "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?);");
            stmt.BindText(1, rule.deviceId);
            stmt.BindText(2, rule.metricKey);
            stmt.BindText(3, AlarmStrategyTypeToString(rule.strategyType));
            stmt.BindText(4, AlarmSeverityToString(rule.severity));
            stmt.BindDouble(5, rule.thresholdVal);
            stmt.BindDouble(6, rule.hysteresisVal);
            stmt.BindInt64(7, rule.durationMs);
            stmt.BindInt(8, rule.enabled ? 1 : 0);
            stmt.BindText(9, rule.messageTemplate);
            stmt.Step();
            return Result<std::int64_t>::Ok(db_.LastInsertRowId());
        }

        SqliteStatement stmt = db_.Prepare(
            "UPDATE alarm_rules SET device_id=?, metric_key=?, strategy_type=?, severity=?, "
            "threshold_val=?, hysteresis_val=?, duration_ms=?, enabled=?, message_template=? "
            "WHERE rule_id=?;");
        stmt.BindText(1, rule.deviceId);
        stmt.BindText(2, rule.metricKey);
        stmt.BindText(3, AlarmStrategyTypeToString(rule.strategyType));
        stmt.BindText(4, AlarmSeverityToString(rule.severity));
        stmt.BindDouble(5, rule.thresholdVal);
        stmt.BindDouble(6, rule.hysteresisVal);
        stmt.BindInt64(7, rule.durationMs);
        stmt.BindInt(8, rule.enabled ? 1 : 0);
        stmt.BindText(9, rule.messageTemplate);
        stmt.BindInt64(10, rule.ruleId);
        stmt.Step();
        return Result<std::int64_t>::Ok(rule.ruleId);
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

Result<void> SqliteAlarmRepository::DeleteRule(std::int64_t ruleId) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare("DELETE FROM alarm_rules WHERE rule_id = ?;");
        stmt.BindInt64(1, ruleId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<std::vector<AlarmRule>> SqliteAlarmRepository::FindRulesByDevice(
    const std::string& deviceId) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT rule_id, device_id, metric_key, strategy_type, severity, "
            "threshold_val, hysteresis_val, duration_ms, enabled, message_template "
            "FROM alarm_rules WHERE device_id = ? ORDER BY rule_id ASC;");
        stmt.BindText(1, deviceId);
        std::vector<AlarmRule> out;
        while (stmt.Step()) {
            out.push_back(MapAlarmRuleRow(stmt));
        }
        return Result<std::vector<AlarmRule>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<AlarmRule>>::Err(ex.GetError());
    }
}

Result<std::vector<AlarmRule>> SqliteAlarmRepository::FindAllEnabledRules() const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT rule_id, device_id, metric_key, strategy_type, severity, "
            "threshold_val, hysteresis_val, duration_ms, enabled, message_template "
            "FROM alarm_rules WHERE enabled = 1 ORDER BY rule_id ASC;");
        std::vector<AlarmRule> out;
        while (stmt.Step()) {
            out.push_back(MapAlarmRuleRow(stmt));
        }
        return Result<std::vector<AlarmRule>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<AlarmRule>>::Err(ex.GetError());
    }
}

Result<std::int64_t> SqliteAlarmRepository::RaiseAlarm(const Alarm& alarm) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO alarms("
            "rule_id, device_id, metric_key, severity, state, triggered_val, message, raised_at_ms) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?);");
        BindOptionalInt64(stmt, 1, alarm.ruleId);
        stmt.BindText(2, alarm.deviceId);
        stmt.BindText(3, alarm.metricKey);
        stmt.BindText(4, AlarmSeverityToString(alarm.severity));
        stmt.BindText(5, AlarmStateToString(alarm.state));
        stmt.BindDouble(6, alarm.triggeredValue);
        stmt.BindText(7, alarm.message);
        stmt.BindInt64(8, alarm.raisedAtMs);
        stmt.Step();
        return Result<std::int64_t>::Ok(db_.LastInsertRowId());
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

Result<void> SqliteAlarmRepository::AcknowledgeAlarm(std::int64_t alarmId,
                                                     std::int64_t userId,
                                                     std::int64_t ackAtMs,
                                                     const std::string& note) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "UPDATE alarms SET state='ACKNOWLEDGED', ack_at_ms=?, ack_by_user_id=?, ack_note=? "
            "WHERE alarm_id=? AND state='ACTIVE';");
        stmt.BindInt64(1, ackAtMs);
        BindOptionalInt64(stmt, 2, userId);
        stmt.BindText(3, note);
        stmt.BindInt64(4, alarmId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<void> SqliteAlarmRepository::ClearAlarm(std::int64_t alarmId,
                                               std::int64_t clearedAtMs) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "UPDATE alarms SET state='CLEARED', cleared_at_ms=? WHERE alarm_id=?;");
        stmt.BindInt64(1, clearedAtMs);
        stmt.BindInt64(2, alarmId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<std::vector<Alarm>> SqliteAlarmRepository::FindAlarms(bool includeCleared,
                                                             std::size_t limit) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        const std::string sql = includeCleared
            ? "SELECT alarm_id, rule_id, device_id, metric_key, severity, state, triggered_val, "
              "message, raised_at_ms, ack_at_ms, ack_by_user_id, ack_note, cleared_at_ms "
              "FROM alarms ORDER BY raised_at_ms DESC LIMIT ?;"
            : "SELECT alarm_id, rule_id, device_id, metric_key, severity, state, triggered_val, "
              "message, raised_at_ms, ack_at_ms, ack_by_user_id, ack_note, cleared_at_ms "
              "FROM alarms WHERE state != 'CLEARED' ORDER BY raised_at_ms DESC LIMIT ?;";
        SqliteStatement stmt = db_.Prepare(sql);
        stmt.BindInt64(1, static_cast<std::int64_t>(limit == 0U ? 500U : limit));

        std::vector<Alarm> out;
        while (stmt.Step()) {
            Alarm a;
            a.alarmId = stmt.ColumnInt64(0);
            a.ruleId = stmt.ColumnIsNull(1) ? 0 : stmt.ColumnInt64(1);
            a.deviceId = stmt.ColumnText(2);
            a.metricKey = stmt.ColumnText(3);
            ParseAlarmSeverity(stmt.ColumnText(4), a.severity);
            ParseAlarmState(stmt.ColumnText(5), a.state);
            a.triggeredValue = stmt.ColumnDouble(6);
            a.message = stmt.ColumnText(7);
            a.raisedAtMs = stmt.ColumnInt64(8);
            a.ackAtMs = stmt.ColumnIsNull(9) ? 0 : stmt.ColumnInt64(9);
            a.ackByUserId = stmt.ColumnIsNull(10) ? 0 : stmt.ColumnInt64(10);
            a.ackNote = stmt.ColumnText(11);
            a.clearedAtMs = stmt.ColumnIsNull(12) ? 0 : stmt.ColumnInt64(12);
            out.push_back(a);
        }
        return Result<std::vector<Alarm>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<Alarm>>::Err(ex.GetError());
    }
}

Result<AlarmCountBySeverity> SqliteAlarmRepository::CountBySeverity(
    std::int64_t fromEpochMs,
    std::int64_t toEpochMs) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT severity, COUNT(*) FROM alarms "
            "WHERE raised_at_ms BETWEEN ? AND ? GROUP BY severity;");
        stmt.BindInt64(1, fromEpochMs);
        stmt.BindInt64(2, toEpochMs);
        AlarmCountBySeverity counts;
        while (stmt.Step()) {
            const std::string sev = stmt.ColumnText(0);
            const std::int64_t n = stmt.ColumnInt64(1);
            if (sev == "INFO") counts.infoCount = n;
            else if (sev == "WARNING") counts.warningCount = n;
            else if (sev == "CRITICAL") counts.criticalCount = n;
        }
        return Result<AlarmCountBySeverity>::Ok(counts);
    } catch (const PersistenceException& ex) {
        return Result<AlarmCountBySeverity>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteTestSequenceRepository
// ===========================================================================
SqliteTestSequenceRepository::SqliteTestSequenceRepository(SqliteDatabase& db) : db_(db) {}

std::vector<TestStepDef> SqliteTestSequenceRepository::LoadStepsLocked(
    const std::string& sequenceId) const {
    SqliteStatement stmt = db_.Prepare(
        "SELECT step_id, sequence_id, step_order, step_name, command_type, "
        "params_json, timeout_ms, retry_count FROM test_steps "
        "WHERE sequence_id = ? ORDER BY step_order ASC;");
    stmt.BindText(1, sequenceId);
    std::vector<TestStepDef> steps;
    while (stmt.Step()) {
        TestStepDef st;
        st.stepId = stmt.ColumnInt64(0);
        st.sequenceId = stmt.ColumnText(1);
        st.stepOrder = stmt.ColumnInt(2);
        st.stepName = stmt.ColumnText(3);
        st.commandType = stmt.ColumnText(4);
        st.paramsJson = stmt.ColumnText(5);
        st.timeoutMs = stmt.ColumnInt(6);
        st.retryCount = stmt.ColumnInt(7);
        steps.push_back(st);
    }
    return steps;
}

Result<void> SqliteTestSequenceRepository::SaveSequence(const TestSequence& sequence) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteTransaction tx(db_);
        const std::string createdUtc = sequence.createdAtUtc.empty()
            ? FormatUtcIso8601(NowEpochMs())
            : sequence.createdAtUtc;

        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO test_sequences("
            "sequence_id, name, description, device_protocol, stop_on_fail, version, "
            "created_by, created_at_utc) VALUES(?, ?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT(sequence_id) DO UPDATE SET "
            "name=excluded.name, description=excluded.description, "
            "device_protocol=excluded.device_protocol, stop_on_fail=excluded.stop_on_fail, "
            "version=excluded.version;");
        stmt.BindText(1, sequence.sequenceId);
        stmt.BindText(2, sequence.name);
        stmt.BindText(3, sequence.description);
        stmt.BindText(4, ProtocolTypeToString(sequence.deviceProtocol));
        stmt.BindInt(5, sequence.stopOnFail ? 1 : 0);
        stmt.BindInt(6, sequence.version);
        BindOptionalInt64(stmt, 7, sequence.createdByUserId);
        stmt.BindText(8, createdUtc);
        stmt.Step();

        SqliteStatement del = db_.Prepare("DELETE FROM test_steps WHERE sequence_id = ?;");
        del.BindText(1, sequence.sequenceId);
        del.Step();

        SqliteStatement ins = db_.Prepare(
            "INSERT INTO test_steps("
            "sequence_id, step_order, step_name, command_type, params_json, timeout_ms, retry_count) "
            "VALUES(?, ?, ?, ?, ?, ?, ?);");
        for (std::size_t i = 0U; i < sequence.steps.size(); ++i) {
            const TestStepDef& st = sequence.steps[i];
            ins.Reset();
            ins.ClearBindings();
            ins.BindText(1, sequence.sequenceId);
            ins.BindInt(2, st.stepOrder > 0 ? st.stepOrder : static_cast<int>(i + 1U));
            ins.BindText(3, st.stepName);
            ins.BindText(4, st.commandType);
            ins.BindText(5, st.paramsJson.empty() ? "{}" : st.paramsJson);
            ins.BindInt(6, st.timeoutMs);
            ins.BindInt(7, st.retryCount);
            ins.Step();
        }
        tx.Commit();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<void> SqliteTestSequenceRepository::DeleteSequence(const std::string& sequenceId) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare("DELETE FROM test_sequences WHERE sequence_id = ?;");
        stmt.BindText(1, sequenceId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<TestSequence> SqliteTestSequenceRepository::FindById(const std::string& sequenceId) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT sequence_id, name, description, device_protocol, stop_on_fail, "
            "version, created_by, created_at_utc FROM test_sequences WHERE sequence_id = ?;");
        stmt.BindText(1, sequenceId);
        if (!stmt.Step()) {
            return Result<TestSequence>::Err(ErrorCode::NotFound, "Sequence not found.", sequenceId);
        }
        TestSequence seq;
        seq.sequenceId = stmt.ColumnText(0);
        seq.name = stmt.ColumnText(1);
        seq.description = stmt.ColumnText(2);
        ParseProtocolType(stmt.ColumnText(3), seq.deviceProtocol);
        seq.stopOnFail = (stmt.ColumnInt(4) != 0);
        seq.version = stmt.ColumnInt(5);
        seq.createdByUserId = stmt.ColumnIsNull(6) ? 0 : stmt.ColumnInt64(6);
        seq.createdAtUtc = stmt.ColumnText(7);
        seq.steps = LoadStepsLocked(seq.sequenceId);
        return Result<TestSequence>::Ok(seq);
    } catch (const PersistenceException& ex) {
        return Result<TestSequence>::Err(ex.GetError());
    }
}

Result<std::vector<TestSequence>> SqliteTestSequenceRepository::FindAll() const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT sequence_id, name, description, device_protocol, stop_on_fail, "
            "version, created_by, created_at_utc FROM test_sequences ORDER BY name ASC;");
        std::vector<TestSequence> list;
        while (stmt.Step()) {
            TestSequence seq;
            seq.sequenceId = stmt.ColumnText(0);
            seq.name = stmt.ColumnText(1);
            seq.description = stmt.ColumnText(2);
            ParseProtocolType(stmt.ColumnText(3), seq.deviceProtocol);
            seq.stopOnFail = (stmt.ColumnInt(4) != 0);
            seq.version = stmt.ColumnInt(5);
            seq.createdByUserId = stmt.ColumnIsNull(6) ? 0 : stmt.ColumnInt64(6);
            seq.createdAtUtc = stmt.ColumnText(7);
            list.push_back(seq);
        }
        for (std::size_t i = 0U; i < list.size(); ++i) {
            list[i].steps = LoadStepsLocked(list[i].sequenceId);
        }
        return Result<std::vector<TestSequence>>::Ok(std::move(list));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<TestSequence>>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteTestResultRepository
// ===========================================================================
SqliteTestResultRepository::SqliteTestResultRepository(SqliteDatabase& db) : db_(db) {}

Result<void> SqliteTestResultRepository::CreateRun(const TestRun& run) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO test_runs("
            "run_id, sequence_id, device_id, triggered_by, status, started_at_ms, "
            "finished_at_ms, summary_text, correlation_id) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?);");
        stmt.BindText(1, run.runId);
        stmt.BindText(2, run.sequenceId);
        stmt.BindText(3, run.deviceId);
        BindOptionalInt64(stmt, 4, run.triggeredByUserId);
        stmt.BindText(5, TestRunStatusToString(run.status));
        stmt.BindInt64(6, run.startedAtMs);
        BindOptionalInt64(stmt, 7, run.finishedAtMs);
        stmt.BindText(8, run.summaryText);
        stmt.BindText(9, run.correlationId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<void> SqliteTestResultRepository::UpdateRunStatus(const std::string& runId,
                                                         TestRunStatus status,
                                                         std::int64_t finishedAtMs,
                                                         const std::string& summaryText) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "UPDATE test_runs SET status=?, finished_at_ms=?, summary_text=? WHERE run_id=?;");
        stmt.BindText(1, TestRunStatusToString(status));
        BindOptionalInt64(stmt, 2, finishedAtMs);
        stmt.BindText(3, summaryText);
        stmt.BindText(4, runId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<std::int64_t> SqliteTestResultRepository::SaveStepResult(const TestStepResult& result) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO test_step_results("
            "run_id, step_id, step_order, step_name, passed, measured_val, expected_expr, "
            "duration_ms, error_message, executed_at_ms) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");
        stmt.BindText(1, result.runId);
        BindOptionalInt64(stmt, 2, result.stepId);
        stmt.BindInt(3, result.stepOrder);
        stmt.BindText(4, result.stepName);
        stmt.BindInt(5, result.passed ? 1 : 0);
        stmt.BindText(6, result.measuredVal);
        stmt.BindText(7, result.expectedExpr);
        stmt.BindInt64(8, result.durationMs);
        stmt.BindText(9, result.errorMessage);
        stmt.BindInt64(10, result.executedAtMs);
        stmt.Step();
        return Result<std::int64_t>::Ok(db_.LastInsertRowId());
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

Result<std::vector<TestRun>> SqliteTestResultRepository::FindRecentRuns(
    const std::string& deviceIdFilter,
    std::size_t limit) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = deviceIdFilter.empty()
            ? db_.Prepare(
                "SELECT run_id, sequence_id, device_id, triggered_by, status, "
                "started_at_ms, finished_at_ms, summary_text, correlation_id "
                "FROM test_runs ORDER BY started_at_ms DESC LIMIT ?;")
            : db_.Prepare(
                "SELECT run_id, sequence_id, device_id, triggered_by, status, "
                "started_at_ms, finished_at_ms, summary_text, correlation_id "
                "FROM test_runs WHERE device_id = ? ORDER BY started_at_ms DESC LIMIT ?;");
        if (deviceIdFilter.empty()) {
            stmt.BindInt64(1, static_cast<std::int64_t>(limit == 0U ? 100U : limit));
        } else {
            stmt.BindText(1, deviceIdFilter);
            stmt.BindInt64(2, static_cast<std::int64_t>(limit == 0U ? 100U : limit));
        }

        std::vector<TestRun> runs;
        while (stmt.Step()) {
            TestRun r;
            r.runId = stmt.ColumnText(0);
            r.sequenceId = stmt.ColumnText(1);
            r.deviceId = stmt.ColumnText(2);
            r.triggeredByUserId = stmt.ColumnIsNull(3) ? 0 : stmt.ColumnInt64(3);
            ParseTestRunStatus(stmt.ColumnText(4), r.status);
            r.startedAtMs = stmt.ColumnInt64(5);
            r.finishedAtMs = stmt.ColumnIsNull(6) ? 0 : stmt.ColumnInt64(6);
            r.summaryText = stmt.ColumnText(7);
            r.correlationId = stmt.ColumnText(8);
            runs.push_back(r);
        }
        return Result<std::vector<TestRun>>::Ok(std::move(runs));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<TestRun>>::Err(ex.GetError());
    }
}

Result<std::vector<TestStepResult>> SqliteTestResultRepository::FindStepResults(
    const std::string& runId) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT result_id, run_id, step_id, step_order, step_name, passed, "
            "measured_val, expected_expr, duration_ms, error_message, executed_at_ms "
            "FROM test_step_results WHERE run_id = ? ORDER BY step_order ASC, result_id ASC;");
        stmt.BindText(1, runId);

        std::vector<TestStepResult> out;
        while (stmt.Step()) {
            TestStepResult sr;
            sr.resultId = stmt.ColumnInt64(0);
            sr.runId = stmt.ColumnText(1);
            sr.stepId = stmt.ColumnIsNull(2) ? 0 : stmt.ColumnInt64(2);
            sr.stepOrder = stmt.ColumnInt(3);
            sr.stepName = stmt.ColumnText(4);
            sr.passed = (stmt.ColumnInt(5) != 0);
            sr.measuredVal = stmt.ColumnText(6);
            sr.expectedExpr = stmt.ColumnText(7);
            sr.durationMs = stmt.ColumnInt64(8);
            sr.errorMessage = stmt.ColumnText(9);
            sr.executedAtMs = stmt.ColumnInt64(10);
            out.push_back(sr);
        }
        return Result<std::vector<TestStepResult>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<TestStepResult>>::Err(ex.GetError());
    }
}

Result<TestRunSummaryStats> SqliteTestResultRepository::ComputeSummary(
    std::int64_t fromEpochMs,
    std::int64_t toEpochMs) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT status, COUNT(*) FROM test_runs "
            "WHERE started_at_ms BETWEEN ? AND ? GROUP BY status;");
        stmt.BindInt64(1, fromEpochMs);
        stmt.BindInt64(2, toEpochMs);

        TestRunSummaryStats stats;
        while (stmt.Step()) {
            const std::string status = stmt.ColumnText(0);
            const std::int64_t n = stmt.ColumnInt64(1);
            stats.totalRuns += n;
            if (status == "PASSED") stats.passedRuns += n;
            else if (status == "FAILED") stats.failedRuns += n;
            else if (status == "ABORTED") stats.abortedRuns += n;
        }
        return Result<TestRunSummaryStats>::Ok(stats);
    } catch (const PersistenceException& ex) {
        return Result<TestRunSummaryStats>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteUserRepository
// ===========================================================================
SqliteUserRepository::SqliteUserRepository(SqliteDatabase& db) : db_(db) {}

void SqliteUserRepository::LoadRolePermissionsLocked(
    std::int64_t roleId,
    std::unordered_set<std::string>& outPerms) const {
    outPerms.clear();
    SqliteStatement stmt = db_.Prepare(
        "SELECT permission_key FROM role_permissions WHERE role_id = ?;");
    stmt.BindInt64(1, roleId);
    while (stmt.Step()) {
        outPerms.insert(stmt.ColumnText(0));
    }
}

UserAccount SqliteUserRepository::MapUserRow(SqliteStatement& stmt) const {
    UserAccount u;
    u.userId = stmt.ColumnInt64(0);
    u.username = stmt.ColumnText(1);
    u.displayName = stmt.ColumnText(2);
    u.passwordHash = stmt.ColumnBlob(3);
    u.passwordSalt = stmt.ColumnBlob(4);
    u.hashIterations = stmt.ColumnInt(5);
    u.roleId = stmt.ColumnInt64(6);
    u.roleName = stmt.ColumnText(7);
    u.isActive = (stmt.ColumnInt(8) != 0);
    u.failedAttempts = stmt.ColumnInt(9);
    u.lockedUntilUtc = stmt.ColumnText(10);
    u.lastLoginUtc = stmt.ColumnText(11);
    u.createdAtUtc = stmt.ColumnText(12);
    return u;
}

Result<std::int64_t> SqliteUserRepository::CreateUser(const UserAccount& user) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        const std::string createdUtc = user.createdAtUtc.empty()
            ? FormatUtcIso8601(NowEpochMs())
            : user.createdAtUtc;
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO users("
            "username, display_name, password_hash, password_salt, hash_iterations, "
            "role_id, is_active, created_at_utc) VALUES(?, ?, ?, ?, ?, ?, ?, ?);");
        stmt.BindText(1, user.username);
        stmt.BindText(2, user.displayName);
        stmt.BindBlob(3, user.passwordHash);
        stmt.BindBlob(4, user.passwordSalt);
        stmt.BindInt(5, user.hashIterations);
        stmt.BindInt64(6, user.roleId);
        stmt.BindInt(7, user.isActive ? 1 : 0);
        stmt.BindText(8, createdUtc);
        stmt.Step();
        return Result<std::int64_t>::Ok(db_.LastInsertRowId());
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

Result<void> SqliteUserRepository::UpdateUser(const UserAccount& user) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "UPDATE users SET display_name=?, password_hash=?, password_salt=?, "
            "hash_iterations=?, role_id=?, is_active=? WHERE user_id=?;");
        stmt.BindText(1, user.displayName);
        stmt.BindBlob(2, user.passwordHash);
        stmt.BindBlob(3, user.passwordSalt);
        stmt.BindInt(4, user.hashIterations);
        stmt.BindInt64(5, user.roleId);
        stmt.BindInt(6, user.isActive ? 1 : 0);
        stmt.BindInt64(7, user.userId);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

Result<UserAccount> SqliteUserRepository::FindByUsername(const std::string& username) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT u.user_id, u.username, u.display_name, u.password_hash, u.password_salt, "
            "u.hash_iterations, u.role_id, r.name, u.is_active, u.failed_attempts, "
            "u.locked_until_utc, u.last_login_utc, u.created_at_utc "
            "FROM users u JOIN roles r ON r.role_id = u.role_id WHERE u.username = ?;");
        stmt.BindText(1, username);
        if (!stmt.Step()) {
            return Result<UserAccount>::Err(ErrorCode::NotFound, "User not found.", username);
        }
        UserAccount u = MapUserRow(stmt);
        LoadRolePermissionsLocked(u.roleId, u.permissions);
        return Result<UserAccount>::Ok(u);
    } catch (const PersistenceException& ex) {
        return Result<UserAccount>::Err(ex.GetError());
    }
}

Result<UserAccount> SqliteUserRepository::FindById(std::int64_t userId) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT u.user_id, u.username, u.display_name, u.password_hash, u.password_salt, "
            "u.hash_iterations, u.role_id, r.name, u.is_active, u.failed_attempts, "
            "u.locked_until_utc, u.last_login_utc, u.created_at_utc "
            "FROM users u JOIN roles r ON r.role_id = u.role_id WHERE u.user_id = ?;");
        stmt.BindInt64(1, userId);
        if (!stmt.Step()) {
            return Result<UserAccount>::Err(ErrorCode::NotFound, "User not found.");
        }
        UserAccount u = MapUserRow(stmt);
        LoadRolePermissionsLocked(u.roleId, u.permissions);
        return Result<UserAccount>::Ok(u);
    } catch (const PersistenceException& ex) {
        return Result<UserAccount>::Err(ex.GetError());
    }
}

Result<std::vector<UserAccount>> SqliteUserRepository::FindAllUsers() const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT u.user_id, u.username, u.display_name, u.password_hash, u.password_salt, "
            "u.hash_iterations, u.role_id, r.name, u.is_active, u.failed_attempts, "
            "u.locked_until_utc, u.last_login_utc, u.created_at_utc "
            "FROM users u JOIN roles r ON r.role_id = u.role_id ORDER BY u.username ASC;");
        std::vector<UserAccount> out;
        while (stmt.Step()) {
            out.push_back(MapUserRow(stmt));
        }
        for (std::size_t i = 0U; i < out.size(); ++i) {
            LoadRolePermissionsLocked(out[i].roleId, out[i].permissions);
        }
        return Result<std::vector<UserAccount>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<UserAccount>>::Err(ex.GetError());
    }
}

Result<std::vector<Role>> SqliteUserRepository::FindAllRoles() const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT role_id, name, description FROM roles ORDER BY role_id ASC;");
        std::vector<Role> roles;
        while (stmt.Step()) {
            Role r;
            r.roleId = stmt.ColumnInt64(0);
            r.name = stmt.ColumnText(1);
            r.description = stmt.ColumnText(2);
            roles.push_back(r);
        }
        for (std::size_t i = 0U; i < roles.size(); ++i) {
            LoadRolePermissionsLocked(roles[i].roleId, roles[i].permissions);
        }
        return Result<std::vector<Role>>::Ok(std::move(roles));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<Role>>::Err(ex.GetError());
    }
}

Result<void> SqliteUserRepository::RecordLoginAttempt(std::int64_t userId,
                                                      bool success,
                                                      int failedAttempts,
                                                      const std::string& lockedUntilUtc,
                                                      const std::string& lastLoginUtc) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        if (success) {
            SqliteStatement stmt = db_.Prepare(
                "UPDATE users SET failed_attempts=0, locked_until_utc=NULL, last_login_utc=? "
                "WHERE user_id=?;");
            stmt.BindText(1, lastLoginUtc);
            stmt.BindInt64(2, userId);
            stmt.Step();
        } else {
            SqliteStatement stmt = db_.Prepare(
                "UPDATE users SET failed_attempts=?, locked_until_utc=? WHERE user_id=?;");
            stmt.BindInt(1, failedAttempts);
            BindOptionalText(stmt, 2, lockedUntilUtc);
            stmt.BindInt64(3, userId);
            stmt.Step();
        }
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteConfigRepository
// ===========================================================================
SqliteConfigRepository::SqliteConfigRepository(SqliteDatabase& db) : db_(db) {}

Result<AppSetting> SqliteConfigRepository::Get(const std::string& key) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT setting_key, setting_value, value_type, category, description, "
            "updated_by, updated_at_utc FROM app_settings WHERE setting_key = ?;");
        stmt.BindText(1, key);
        if (!stmt.Step()) {
            return Result<AppSetting>::Err(ErrorCode::NotFound, "Setting not found.", key);
        }
        return Result<AppSetting>::Ok(MapSettingRow(stmt));
    } catch (const PersistenceException& ex) {
        return Result<AppSetting>::Err(ex.GetError());
    }
}

Result<std::vector<AppSetting>> SqliteConfigRepository::GetAll() const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT setting_key, setting_value, value_type, category, description, "
            "updated_by, updated_at_utc FROM app_settings ORDER BY category ASC, setting_key ASC;");
        std::vector<AppSetting> out;
        while (stmt.Step()) {
            out.push_back(MapSettingRow(stmt));
        }
        return Result<std::vector<AppSetting>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<AppSetting>>::Err(ex.GetError());
    }
}

Result<std::vector<AppSetting>> SqliteConfigRepository::GetByCategory(
    const std::string& category) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "SELECT setting_key, setting_value, value_type, category, description, "
            "updated_by, updated_at_utc FROM app_settings WHERE category = ? "
            "ORDER BY setting_key ASC;");
        stmt.BindText(1, category);
        std::vector<AppSetting> out;
        while (stmt.Step()) {
            out.push_back(MapSettingRow(stmt));
        }
        return Result<std::vector<AppSetting>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<AppSetting>>::Err(ex.GetError());
    }
}

Result<void> SqliteConfigRepository::Upsert(const AppSetting& setting) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        const std::string nowUtc = FormatUtcIso8601(NowEpochMs());
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO app_settings("
            "setting_key, setting_value, value_type, category, description, updated_by, updated_at_utc) "
            "VALUES(?, ?, ?, ?, ?, ?, ?) "
            "ON CONFLICT(setting_key) DO UPDATE SET "
            "setting_value=excluded.setting_value, value_type=excluded.value_type, "
            "category=excluded.category, description=excluded.description, "
            "updated_by=excluded.updated_by, updated_at_utc=excluded.updated_at_utc;");
        stmt.BindText(1, setting.key);
        stmt.BindText(2, setting.value);
        stmt.BindText(3, setting.valueType.empty() ? "STRING" : setting.valueType);
        stmt.BindText(4, setting.category.empty() ? "GENERAL" : setting.category);
        stmt.BindText(5, setting.description);
        BindOptionalInt64(stmt, 6, setting.updatedByUserId);
        stmt.BindText(7, nowUtc);
        stmt.Step();
        return Result<void>::Ok();
    } catch (const PersistenceException& ex) {
        return Result<void>::Err(ex.GetError());
    }
}

// ===========================================================================
// SqliteAuditLogRepository
// ===========================================================================
SqliteAuditLogRepository::SqliteAuditLogRepository(SqliteDatabase& db) : db_(db) {}

Result<std::int64_t> SqliteAuditLogRepository::Append(const AuditLogEntry& entry) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare(
            "INSERT INTO audit_logs("
            "timestamp_ms, user_id, username, category, action, target_id, details_json, correlation_id) "
            "VALUES(?, ?, ?, ?, ?, ?, ?, ?);");
        stmt.BindInt64(1, entry.timestampMs > 0 ? entry.timestampMs : NowEpochMs());
        BindOptionalInt64(stmt, 2, entry.userId);
        stmt.BindText(3, entry.username.empty() ? "system" : entry.username);
        stmt.BindText(4, entry.category);
        stmt.BindText(5, entry.action);
        stmt.BindText(6, entry.targetId);
        stmt.BindText(7, entry.detailsJson.empty() ? "{}" : entry.detailsJson);
        stmt.BindText(8, entry.correlationId);
        stmt.Step();
        return Result<std::int64_t>::Ok(db_.LastInsertRowId());
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

Result<std::vector<AuditLogEntry>> SqliteAuditLogRepository::QueryRecent(
    const std::string& categoryFilter,
    std::size_t limit) const {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = categoryFilter.empty()
            ? db_.Prepare(
                "SELECT audit_id, timestamp_ms, user_id, username, category, action, "
                "target_id, details_json, correlation_id FROM audit_logs "
                "ORDER BY timestamp_ms DESC LIMIT ?;")
            : db_.Prepare(
                "SELECT audit_id, timestamp_ms, user_id, username, category, action, "
                "target_id, details_json, correlation_id FROM audit_logs "
                "WHERE category = ? ORDER BY timestamp_ms DESC LIMIT ?;");
        if (categoryFilter.empty()) {
            stmt.BindInt64(1, static_cast<std::int64_t>(limit == 0U ? 200U : limit));
        } else {
            stmt.BindText(1, categoryFilter);
            stmt.BindInt64(2, static_cast<std::int64_t>(limit == 0U ? 200U : limit));
        }

        std::vector<AuditLogEntry> out;
        while (stmt.Step()) {
            AuditLogEntry e;
            e.auditId = stmt.ColumnInt64(0);
            e.timestampMs = stmt.ColumnInt64(1);
            e.userId = stmt.ColumnIsNull(2) ? 0 : stmt.ColumnInt64(2);
            e.username = stmt.ColumnText(3);
            e.category = stmt.ColumnText(4);
            e.action = stmt.ColumnText(5);
            e.targetId = stmt.ColumnText(6);
            e.detailsJson = stmt.ColumnText(7);
            e.correlationId = stmt.ColumnText(8);
            out.push_back(e);
        }
        return Result<std::vector<AuditLogEntry>>::Ok(std::move(out));
    } catch (const PersistenceException& ex) {
        return Result<std::vector<AuditLogEntry>>::Err(ex.GetError());
    }
}

Result<std::int64_t> SqliteAuditLogRepository::PruneOlderThan(std::int64_t cutoffEpochMs) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    try {
        SqliteStatement stmt = db_.Prepare("DELETE FROM audit_logs WHERE timestamp_ms < ?;");
        stmt.BindInt64(1, cutoffEpochMs);
        stmt.Step();
        return Result<std::int64_t>::Ok(static_cast<std::int64_t>(db_.Changes()));
    } catch (const PersistenceException& ex) {
        return Result<std::int64_t>::Err(ex.GetError());
    }
}

}  // namespace infra
}  // namespace idms
