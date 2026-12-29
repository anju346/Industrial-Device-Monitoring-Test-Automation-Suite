#ifndef IDMS_DOMAIN_IREPORT_EXPORT_STRATEGY_H_
#define IDMS_DOMAIN_IREPORT_EXPORT_STRATEGY_H_

#include <string>
#include <vector>

#include "idms/core/Error.h"

namespace idms {
namespace domain {

enum class ReportFormat {
    Csv = 0,
    Html = 1,
    Json = 2
};

inline const char* ReportFormatToString(ReportFormat format) noexcept {
    switch (format) {
        case ReportFormat::Csv:  return "CSV";
        case ReportFormat::Html: return "HTML";
        case ReportFormat::Json: return "JSON";
        default:                 return "UNKNOWN";
    }
}

struct ReportDataSet {
    std::string title;
    std::string subtitle;
    std::string generatedAtUtc;
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;
    std::vector<std::pair<std::string, std::string>> summaryKeyValues;
};

// Strategy pattern interface for pluggable report exporters.
class IReportExportStrategy {
public:
    virtual ~IReportExportStrategy() = default;

    virtual ReportFormat GetFormat() const noexcept = 0;
    virtual const char* GetFileExtension() const noexcept = 0;
    virtual idms::core::Result<std::string> Render(const ReportDataSet& dataSet) const = 0;
};

}  // namespace domain
}  // namespace idms

#endif  // IDMS_DOMAIN_IREPORT_EXPORT_STRATEGY_H_
