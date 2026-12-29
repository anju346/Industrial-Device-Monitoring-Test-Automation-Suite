#ifndef IDMS_UI_ALARMS_VIEW_H_
#define IDMS_UI_ALARMS_VIEW_H_

#include <afxcmn.h>
#include <afxwin.h>

#include <string>
#include <vector>

#include "idms/domain/Entities.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Full Alarm & Event Management tab: virtual (LVS_OWNERDATA) alarms grid with
// RBAC acknowledgement note workflow + alarm rule viewer for selected device.
class CAlarmsView : public CWnd {
public:
    explicit CAlarmsView(AppBootstrap& bootstrap);
    ~CAlarmsView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void SetSelectedDevice(const std::string& deviceId);
    void RefreshAlarms();
    void RefreshRules();
    void SyncPermissions();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);

    afx_msg void OnGetAlarmDispInfo(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnAlarmCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnAlarmSelChanged(NMHDR* pNMHDR, LRESULT* pResult);

    afx_msg void OnAckSelected();
    afx_msg void OnAckAll();
    afx_msg void OnFilterChanged();

    DECLARE_MESSAGE_MAP()

private:
    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgInputBrush_;

    CButton chkShowCleared_;
    CButton btnRefresh_;
    CStatic lblAckNote_;
    CEdit editAckNote_;
    CButton btnAckSelected_;
    CButton btnAckAll_;

    CListCtrl alarmList_;
    CStatic lblRulesTitle_;
    CListCtrl ruleList_;

    std::string rulesDeviceId_;
    std::vector<idms::domain::Alarm> alarms_;
    std::vector<idms::domain::AlarmRule> rules_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_ALARMS_VIEW_H_
