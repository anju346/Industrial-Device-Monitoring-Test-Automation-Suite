#ifndef IDMS_UI_DASHBOARD_VIEW_H_
#define IDMS_UI_DASHBOARD_VIEW_H_

#include <afxwin.h>

#include <string>

#include "idms/ui/AppBootstrap.h"
#include "idms/ui/LiveChartCtrl.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Overview tab featuring 4 owner-drawn industrial KPI cards + embedded live
// telemetry chart preview synced with the selected device.
class CDashboardView : public CWnd {
public:
    explicit CDashboardView(AppBootstrap& bootstrap);
    ~CDashboardView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void SetSelectedDevice(const std::string& deviceId);
    void RefreshMetrics();
    void RefreshChart();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);

    DECLARE_MESSAGE_MAP()

private:
    struct KpiCard {
        CString label;
        CString value;
        CString detail;
        COLORREF accent;
    };

    void UpdateKpiData();
    void DrawKpiCard(CDC& dc, const CRect& rect, const KpiCard& card);

    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CLiveChartCtrl previewChart_;
    std::string selectedDeviceId_;
    std::string selectedMetricKey_;
    std::string selectedMetricUnit_;
    KpiCard cards_[4];
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_DASHBOARD_VIEW_H_
