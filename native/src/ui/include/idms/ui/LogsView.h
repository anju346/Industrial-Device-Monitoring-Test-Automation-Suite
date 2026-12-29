#ifndef IDMS_UI_LOGS_VIEW_H_
#define IDMS_UI_LOGS_VIEW_H_

#include <afxcmn.h>
#include <afxwin.h>

#include <vector>

#include "idms/core/ILogger.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Structured Diagnostics Log Viewer backed by AsyncLogger's in-memory ring
// buffer using a virtual (LVS_OWNERDATA) monospace CListCtrl.
class CLogsView : public CWnd {
public:
    explicit CLogsView(AppBootstrap& bootstrap);
    ~CLogsView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void RefreshLogs();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnListCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnFilterChanged();

    DECLARE_MESSAGE_MAP()

private:
    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgInputBrush_;

    CStatic lblLevel_, lblSearch_, lblCount_;
    CComboBox comboLevel_;
    CEdit editSearch_;
    CButton chkAutoFollow_;
    CButton btnRefresh_;
    CListCtrl list_;

    std::vector<idms::core::LogRecord> filtered_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_LOGS_VIEW_H_
