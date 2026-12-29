#include "idms/app/ReportingService.h"

#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

#include "idms/app/AuthService.h"
#include "idms/app/ReportExportStrategies.h"
#include "idms/core/TimeUtils.h"

namespace idms {
namespace app {

using idms::core::ErrorCode;
using idms::core::FormatUtcIso8601;
using idms::core::NowEpochMs;
using idms::core::Result;
using namespace idms::domain;
using namespace idms::domain::Permissions;

namespace {

std::string FmtNum(double val, int precision = 2) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision) << val;
    return oss.str();
}

}  // namespace

ReportingService::ReportingService(ITelemetryRepository& telemetryRepo,
                                   IAlarmRepository& alarmRepo,
                                   ITestResultRepository& testResultRepo,
                                   AuditTrailService& auditService)
    : telemetryRepo_(telemetryRepo),
      alarmRepo_(alarmRepo),
      testResultRepo_(testResultRepo),
      auditService_(auditService) {}

Result<ReportDataSet> ReportingService::BuildTelemetryReport(const std::string& deviceId,
                                                             const std::string& metricKey,
                                                             std::int64_t fromEpochMs,
                                                             std::int64_t toEpochMs,
                                                             std::size_t maxRows) const {
    auto statsRes = telemetryRepo_.ComputeStats(deviceId, metricKey, fromEpochMs, toEpochMs);
    if (statsRes.IsError()) {
        return Result<ReportDataSet>::Err(statsRes.GetError());
    }
    auto rowsRes = telemetryRepo_.QueryRange(deviceId, metricKey, fromEpochMs, toEpochMs, maxRows);
    if (rowsRes.IsError()) {
        return Result<ReportDataSet>::Err(rowsRes.GetError());
    }

    ReportDataSet ds;
    ds.title = "Telemetry Analytics Report";
    ds.subtitle = deviceId + " / " + metricKey;
    ds.generatedAtUtc = FormatUtcIso8601(NowEpochMs());
    ds.summaryKeyValues.push_back(std::make_pair("Samples", std::to_string(statsRes.Value().sampleCount)));
    ds.summaryKeyValues.push_back(std::make_pair("Min", FmtNum(statsRes.Value().minVal)));
    ds.summaryKeyValues.push_back(std::make_pair("Max", FmtNum(statsRes.Value().maxVal)));
    ds.summaryKeyValues.push_back(std::make_pair("Avg", FmtNum(statsRes.Value().avgVal)));

    ds.columns.push_back("Timestamp UTC");
    ds.columns.push_back("Device");
    ds.columns.push_back("Metric");
    ds.columns.push_back("Value");
    ds.columns.push_back("Quality");

    const std::vector<TelemetrySample>& samples = rowsRes.Value();
    ds.rows.reserve(samples.size());
    for (std::size_t i = 0U; i < samples.size(); ++i) {
        std::vector<std::string> row;
        row.push_back(FormatUtcIso8601(samples[i].timestampMs));
        row.push_back(samples[i].deviceId);
        row.push_back(samples[i].metricKey);
        row.push_back(FmtNum(samples[i].value, 3));
        row.push_back(samples[i].quality == SampleQuality::Good ? "GOOD" : "DEGRADED");
        ds.rows.push_back(std::move(row));
    }
    return Result<ReportDataSet>::Ok(std::move(ds));
}

Result<ReportDataSet> ReportingService::BuildAlarmSummaryReport(std::int64_t fromEpochMs,
                                                                std::int64_t toEpochMs,
                                                                bool includeCleared,
                                                                std::size_t limit) const {
    auto countRes = alarmRepo_.CountBySeverity(fromEpochMs, toEpochMs);
    if (countRes.IsError()) {
        return Result<ReportDataSet>::Err(countRes.GetError());
    }
    auto listRes = alarmRepo_.FindAlarms(includeCleared, limit);
    if (listRes.IsError()) {
        return Result<ReportDataSet>::Err(listRes.GetError());
    }

    ReportDataSet ds;
    ds.title = "Alarm & Event Summary Report";
    ds.subtitle = "Severity Distribution & History";
    ds.generatedAtUtc = FormatUtcIso8601(NowEpochMs());
    ds.summaryKeyValues.push_back(std::make_pair("Critical", std::to_string(countRes.Value().criticalCount)));
    ds.summaryKeyValues.push_back(std::make_pair("Warning", std::to_string(countRes.Value().warningCount)));
    ds.summaryKeyValues.push_back(std::make_pair("Info", std::to_string(countRes.Value().infoCount)));

    ds.columns.push_back("Raised UTC");
    ds.columns.push_back("Severity");
    ds.columns.push_back("State");
    ds.columns.push_back("Device");
    ds.columns.push_back("Metric");
    ds.columns.push_back("Value");
    ds.columns.push_back("Message");

    const std::vector<Alarm>& alarms = listRes.Value();
    ds.rows.reserve(alarms.size());
    for (std::size_t i = 0U; i < alarms.size(); ++i) {
        std::vector<std::string> row;
        row.push_back(FormatUtcIso8601(alarms[i].raisedAtMs));
        row.push_back(AlarmSeverityToString(alarms[i].severity));
        row.push_back(AlarmStateToString(alarms[i].state));
        row.push_back(alarms[i].deviceId);
        row.push_back(alarms[i].metricKey);
        row.push_back(FmtNum(alarms[i].triggeredValue));
        row.push_back(alarms[i].message);
        ds.rows.push_back(std::move(row));
    }
    return Result<ReportDataSet>::Ok(std::move(ds));
}

Result<ReportDataSet> ReportingService::BuildTestRunReport(const std::string& deviceIdFilter,
                                                           std::size_t limit) const {
    const std::int64_t now = NowEpochMs();
    auto statsRes = testResultRepo_.ComputeSummary(0, now + 86400000LL);
    if (statsRes.IsError()) {
        return Result<ReportDataSet>::Err(statsRes.GetError());
    }
    auto runsRes = testResultRepo_.FindRecentRuns(deviceIdFilter, limit);
    if (runsRes.IsError()) {
        return Result<ReportDataSet>::Err(runsRes.GetError());
    }

    const TestRunSummaryStats& st = statsRes.Value();
    const double passRate = (st.totalRuns > 0)
        ? (static_cast<double>(st.passedRuns) * 100.0 / static_cast<double>(st.totalRuns))
        : 0.0;

    ReportDataSet ds;
    ds.title = "Automated Test Execution Report";
    ds.subtitle = deviceIdFilter.empty() ? "All Devices" : ("Device: " + deviceIdFilter);
    ds.generatedAtUtc = FormatUtcIso8601(now);
    ds.summaryKeyValues.push_back(std::make_pair("Total Runs", std::to_string(st.totalRuns)));
    ds.summaryKeyValues.push_back(std::make_pair("Passed", std::to_string(st.passedRuns)));
    ds.summaryKeyValues.push_back(std::make_pair("Failed", std::to_string(st.failedRuns)));
    ds.summaryKeyValues.push_back(std::make_pair("Pass Rate", FmtNum(passRate, 1) + "%"));

    ds.columns.push_back("Run ID");
    ds.columns.push_back("Sequence");
    ds.columns.push_back("Device");
    ds.columns.push_back("Status");
    ds.columns.push_back("Started UTC");
    ds.columns.push_back("Summary");

    const std::vector<TestRun>& runs = runsRes.Value();
    ds.rows.reserve(runs.size());
    for (std::size_t i = 0U; i < runs.size(); ++i) {
        std::vector<std::string> row;
        row.push_back(runs[i].runId);
        row.push_back(runs[i].sequenceId);
        row.push_back(runs[i].deviceId);
        row.push_back(TestRunStatusToString(runs[i].status));
        row.push_back(FormatUtcIso8601(runs[i].startedAtMs));
        row.push_back(runs[i].summaryText);
        ds.rows.push_back(std::move(row));
    }
    return Result<ReportDataSet>::Ok(std::move(ds));
}

Result<void> ReportingService::ExportToFile(const AuthService& auth,
                                            const ReportDataSet& dataSet,
                                            ReportFormat format,
                                            const std::string& outputPath) const {
    auto perm = auth.RequirePermission(kReportExport);
    if (perm.IsError()) {
        return perm;
    }
    if (outputPath.empty()) {
        return Result<void>::Err(ErrorCode::InvalidArgument, "Output path cannot be empty.");
    }

    auto exporter = ReportExporterFactory::Create(format);
    auto rendered = exporter->Render(dataSet);
    if (rendered.IsError()) {
        return Result<void>::Err(rendered.GetError());
    }

    std::ofstream ofs(outputPath.c_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        return Result<void>::Err(ErrorCode::IoError, "Failed to open export file.", outputPath);
    }
    const std::string& bytes = rendered.Value();
    ofs.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    ofs.flush();
    if (!ofs.good()) {
        return Result<void>::Err(ErrorCode::IoError, "Failed while writing export file.", outputPath);
    }

    const AuthSession s = auth.GetCurrentSession();
    auditService_.Record(s.userId, s.username, "REPORT", "EXPORT_" + std::string(ReportFormatToString(format)),
                         outputPath);
    return Result<void>::Ok();
}

}  // namespace app
}  // namespace idms
