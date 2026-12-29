#include "idms/app/ReportExportStrategies.h"

#include <cstdio>
#include <sstream>

#include "idms/core/Compat.h"

namespace idms {
namespace app {

using idms::core::MakeUnique;
using idms::core::Result;
using idms::domain::IReportExportStrategy;
using idms::domain::ReportDataSet;
using idms::domain::ReportFormat;

namespace {

std::string EscapeCsvCell(const std::string& raw) {
    bool needsQuotes = false;
    for (std::size_t i = 0U; i < raw.size(); ++i) {
        if (raw[i] == ',' || raw[i] == '\"' || raw[i] == '\n' || raw[i] == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) {
        return raw;
    }
    std::string out("\"");
    for (std::size_t i = 0U; i < raw.size(); ++i) {
        if (raw[i] == '\"') {
            out.append("\"\"");
        } else {
            out.push_back(raw[i]);
        }
    }
    out.push_back('\"');
    return out;
}

std::string EscapeHtml(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 16U);
    for (std::size_t i = 0U; i < raw.size(); ++i) {
        switch (raw[i]) {
            case '&':  out.append("&amp;"); break;
            case '<':  out.append("&lt;"); break;
            case '>':  out.append("&gt;"); break;
            case '\"': out.append("&quot;"); break;
            case '\'': out.append("&#39;"); break;
            default:   out.push_back(raw[i]); break;
        }
    }
    return out;
}

std::string EscapeJson(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 8U);
    for (std::size_t i = 0U; i < raw.size(); ++i) {
        const char ch = raw[i];
        switch (ch) {
            case '\"': out.append("\\\""); break;
            case '\\': out.append("\\\\"); break;
            case '\b': out.append("\\b"); break;
            case '\f': out.append("\\f"); break;
            case '\n': out.append("\\n"); break;
            case '\r': out.append("\\r"); break;
            case '\t': out.append("\\t"); break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20U) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x",
                                  static_cast<unsigned int>(static_cast<unsigned char>(ch)));
                    out.append(buf);
                } else {
                    out.push_back(ch);
                }
                break;
        }
    }
    return out;
}

}  // namespace

Result<std::string> CsvReportExportStrategy::Render(const ReportDataSet& dataSet) const {
    std::ostringstream oss;
    for (std::size_t c = 0U; c < dataSet.columns.size(); ++c) {
        if (c > 0U) oss << ',';
        oss << EscapeCsvCell(dataSet.columns[c]);
    }
    oss << "\r\n";

    for (std::size_t r = 0U; r < dataSet.rows.size(); ++r) {
        const std::vector<std::string>& row = dataSet.rows[r];
        for (std::size_t c = 0U; c < row.size(); ++c) {
            if (c > 0U) oss << ',';
            oss << EscapeCsvCell(row[c]);
        }
        oss << "\r\n";
    }
    return Result<std::string>::Ok(oss.str());
}

Result<std::string> HtmlReportExportStrategy::Render(const ReportDataSet& dataSet) const {
    std::ostringstream oss;
    oss << "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        << "<title>" << EscapeHtml(dataSet.title) << "</title>"
        << "<style>"
        << "body{font-family:'Segoe UI',Arial,sans-serif;background:#1e222a;color:#e5e9f0;margin:24px;}"
        << "h1{margin:0 0 4px 0;font-size:22px;}p.sub{color:#8e98aa;margin:0 0 18px 0;}"
        << ".kpis{display:flex;gap:12px;flex-wrap:wrap;margin-bottom:18px;}"
        << ".kpi{background:#252a34;border:1px solid #383f4c;padding:10px 16px;border-radius:6px;}"
        << ".kpi .k{font-size:11px;color:#8e98aa;text-transform:uppercase;}"
        << ".kpi .v{font-size:18px;font-weight:600;margin-top:2px;}"
        << "table{width:100%;border-collapse:collapse;background:#252a34;border:1px solid #383f4c;}"
        << "th,td{padding:8px 10px;border-bottom:1px solid #383f4c;text-align:left;font-size:13px;}"
        << "th{background:#2c323f;color:#cdd4e0;font-weight:600;}"
        << "</style></head><body>";

    oss << "<h1>" << EscapeHtml(dataSet.title) << "</h1>";
    oss << "<p class=\"sub\">" << EscapeHtml(dataSet.subtitle)
        << " &mdash; Generated UTC: " << EscapeHtml(dataSet.generatedAtUtc) << "</p>";

    if (!dataSet.summaryKeyValues.empty()) {
        oss << "<div class=\"kpis\">";
        for (std::size_t i = 0U; i < dataSet.summaryKeyValues.size(); ++i) {
            oss << "<div class=\"kpi\"><div class=\"k\">"
                << EscapeHtml(dataSet.summaryKeyValues[i].first)
                << "</div><div class=\"v\">"
                << EscapeHtml(dataSet.summaryKeyValues[i].second)
                << "</div></div>";
        }
        oss << "</div>";
    }

    oss << "<table><thead><tr>";
    for (std::size_t c = 0U; c < dataSet.columns.size(); ++c) {
        oss << "<th>" << EscapeHtml(dataSet.columns[c]) << "</th>";
    }
    oss << "</tr></thead><tbody>";

    for (std::size_t r = 0U; r < dataSet.rows.size(); ++r) {
        oss << "<tr>";
        const std::vector<std::string>& row = dataSet.rows[r];
        for (std::size_t c = 0U; c < row.size(); ++c) {
            oss << "<td>" << EscapeHtml(row[c]) << "</td>";
        }
        oss << "</tr>";
    }
    oss << "</tbody></table></body></html>";
    return Result<std::string>::Ok(oss.str());
}

Result<std::string> JsonReportExportStrategy::Render(const ReportDataSet& dataSet) const {
    std::ostringstream oss;
    oss << "{\"title\":\"" << EscapeJson(dataSet.title) << "\""
        << ",\"subtitle\":\"" << EscapeJson(dataSet.subtitle) << "\""
        << ",\"generatedAtUtc\":\"" << EscapeJson(dataSet.generatedAtUtc) << "\""
        << ",\"summary\":{";
    for (std::size_t i = 0U; i < dataSet.summaryKeyValues.size(); ++i) {
        if (i > 0U) oss << ',';
        oss << "\"" << EscapeJson(dataSet.summaryKeyValues[i].first) << "\":\""
            << EscapeJson(dataSet.summaryKeyValues[i].second) << "\"";
    }
    oss << "},\"columns\":[";
    for (std::size_t c = 0U; c < dataSet.columns.size(); ++c) {
        if (c > 0U) oss << ',';
        oss << "\"" << EscapeJson(dataSet.columns[c]) << "\"";
    }
    oss << "],\"rows\":[";
    for (std::size_t r = 0U; r < dataSet.rows.size(); ++r) {
        if (r > 0U) oss << ',';
        oss << '[';
        const std::vector<std::string>& row = dataSet.rows[r];
        for (std::size_t c = 0U; c < row.size(); ++c) {
            if (c > 0U) oss << ',';
            oss << "\"" << EscapeJson(row[c]) << "\"";
        }
        oss << ']';
    }
    oss << "]}";
    return Result<std::string>::Ok(oss.str());
}

std::unique_ptr<IReportExportStrategy> ReportExporterFactory::Create(ReportFormat format) {
    switch (format) {
        case ReportFormat::Csv:  return MakeUnique<CsvReportExportStrategy>();
        case ReportFormat::Html: return MakeUnique<HtmlReportExportStrategy>();
        case ReportFormat::Json: return MakeUnique<JsonReportExportStrategy>();
        default:                 return MakeUnique<CsvReportExportStrategy>();
    }
}

}  // namespace app
}  // namespace idms
