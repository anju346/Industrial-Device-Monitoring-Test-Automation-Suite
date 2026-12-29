#ifndef IDMS_UI_REPORTS_VIEW_H_
#define IDMS_UI_REPORTS_VIEW_H_

#include <afxcmn.h>
#include <afxwin.h>

#include <string>
#include <vector>

#include "idms/domain/IReportExportStrategy.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Reports & Analytics tab: builds Telemetry, Alarm Summary, or Test Run
// datasets, previews them in a virtual CListCtrl, and exports via Strategy
// exporters (RFC-4180 CSV, XSS-safe dark HTML, JSON) using CFileDialog.
class CReportsView : public CWnd {
public:
    explicit CReportsView(AppBootstrap& bootstrap);
    ~CReportsView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void RefreshDevicesList();
    void SyncPermissions();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);

    afx_msg void OnTypeChanged();
    afx_msg void OnDeviceChanged();
    afx_msg void OnGeneratePreview();
    afx_msg void OnExportCsv();
    afx_msg void OnExportHtml();
    afx_msg void OnExportJson();
    afx_msg void OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult);

    DECLARE_MESSAGE_MAP()

private:
    void PopulateMetricsForDevice();
    void ExportCurrent(idms::domain::ReportFormat format, const wchar_t* ext, const wchar_t* filter);
    void RebuildColumns();

    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;

    CStatic lblType_, lblDevice_, lblMetric_, lblRange_, lblSummary_;
    CComboBox comboType_, comboDevice_, comboMetric_, comboRange_;
    CButton btnGenerate_, btnCsv_, btnHtml_, btnJson_;
    CListCtrl previewList_;

    std::vector<std::string> deviceIds_;
    std::vector<std::string> metricKeys_;
    idms::domain::ReportDataSet currentData_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_REPORTS_VIEW_H_
