#ifndef IDMS_APP_REPORTING_SERVICE_H_
#define IDMS_APP_REPORTING_SERVICE_H_

#include <cstddef>
#include <cstdint>
#include <string>

#include "idms/app/AuditTrailService.h"
#include "idms/core/Error.h"
#include "idms/domain/IRepositories.h"
#include "idms/domain/IReportExportStrategy.h"

namespace idms {
namespace app {

class AuthService;

class ReportingService {
public:
    ReportingService(idms::domain::ITelemetryRepository& telemetryRepo,
                     idms::domain::IAlarmRepository& alarmRepo,
                     idms::domain::ITestResultRepository& testResultRepo,
                     AuditTrailService& auditService);

    idms::core::Result<idms::domain::ReportDataSet> BuildTelemetryReport(
        const std::string& deviceId,
        const std::string& metricKey,
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs,
        std::size_t maxRows = 500U) const;

    idms::core::Result<idms::domain::ReportDataSet> BuildAlarmSummaryReport(
        std::int64_t fromEpochMs,
        std::int64_t toEpochMs,
        bool includeCleared = true,
        std::size_t limit = 500U) const;

    idms::core::Result<idms::domain::ReportDataSet> BuildTestRunReport(
        const std::string& deviceIdFilter = std::string(),
        std::size_t limit = 100U) const;

    idms::core::Result<void> ExportToFile(const AuthService& auth,
                                          const idms::domain::ReportDataSet& dataSet,
                                          idms::domain::ReportFormat format,
                                          const std::string& outputPath) const;

private:
    idms::domain::ITelemetryRepository& telemetryRepo_;
    idms::domain::IAlarmRepository& alarmRepo_;
    idms::domain::ITestResultRepository& testResultRepo_;
    AuditTrailService& auditService_;
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_REPORTING_SERVICE_H_
