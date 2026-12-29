#ifndef IDMS_APP_REPORT_EXPORT_STRATEGIES_H_
#define IDMS_APP_REPORT_EXPORT_STRATEGIES_H_

#include <memory>
#include <string>

#include "idms/domain/IReportExportStrategy.h"

namespace idms {
namespace app {

class CsvReportExportStrategy : public idms::domain::IReportExportStrategy {
public:
    idms::domain::ReportFormat GetFormat() const noexcept override {
        return idms::domain::ReportFormat::Csv;
    }
    const char* GetFileExtension() const noexcept override { return ".csv"; }
    idms::core::Result<std::string> Render(
        const idms::domain::ReportDataSet& dataSet) const override;
};

class HtmlReportExportStrategy : public idms::domain::IReportExportStrategy {
public:
    idms::domain::ReportFormat GetFormat() const noexcept override {
        return idms::domain::ReportFormat::Html;
    }
    const char* GetFileExtension() const noexcept override { return ".html"; }
    idms::core::Result<std::string> Render(
        const idms::domain::ReportDataSet& dataSet) const override;
};

class JsonReportExportStrategy : public idms::domain::IReportExportStrategy {
public:
    idms::domain::ReportFormat GetFormat() const noexcept override {
        return idms::domain::ReportFormat::Json;
    }
    const char* GetFileExtension() const noexcept override { return ".json"; }
    idms::core::Result<std::string> Render(
        const idms::domain::ReportDataSet& dataSet) const override;
};

class ReportExporterFactory {
public:
    static std::unique_ptr<idms::domain::IReportExportStrategy> Create(
        idms::domain::ReportFormat format);
};

}  // namespace app
}  // namespace idms

#endif  // IDMS_APP_REPORT_EXPORT_STRATEGIES_H_
