#ifndef IDMS_UI_MONITOR_VIEW_H_
#define IDMS_UI_MONITOR_VIEW_H_

#include <afxwin.h>

#include <string>
#include <vector>

#include "idms/ui/AppBootstrap.h"
#include "idms/ui/LiveChartCtrl.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Dedicated Real-Time Monitoring tab pairing device/metric/window selectors
// with full-bleed double-buffered GDI+ CLiveChartCtrl & live summary stats.
class CMonitorView : public CWnd {
public:
    explicit CMonitorView(AppBootstrap& bootstrap);
    ~CMonitorView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void RefreshDevicesList();
    void SelectDeviceById(const std::string& deviceId);
    void RefreshChart();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnDeviceSelChanged();
    afx_msg void OnMetricSelChanged();
    afx_msg void OnWindowSelChanged();
    afx_msg void OnResetZoom();

    DECLARE_MESSAGE_MAP()

private:
    void PopulateMetricsForSelectedDevice();

    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgPanelBrush_;

    CStatic lblDevice_, lblMetric_, lblWindow_;
    CComboBox comboDevice_, comboMetric_, comboWindow_;
    CButton chkFreeze_;
    CButton btnResetZoom_;
    CStatic lblStats_;
    CLiveChartCtrl chart_;

    std::vector<std::string> deviceIds_;
    std::vector<std::string> metricKeys_;
    std::vector<std::string> metricUnits_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_MONITOR_VIEW_H_
