#ifndef IDMS_UI_MAIN_FRM_H_
#define IDMS_UI_MAIN_FRM_H_

#include <afxcontrolbars.h>
#include <afxframewndex.h>
#include <afxstatusbar.h>
#include <afxtabctrl.h>
#include <afxwin.h>

#include <string>
#include <vector>

#include "idms/ui/AlarmStripPane.h"
#include "idms/ui/AlarmsView.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/ConfigAndAdminView.h"
#include "idms/ui/DashboardView.h"
#include "idms/ui/DeviceExplorerPane.h"
#include "idms/ui/DevicesView.h"
#include "idms/ui/LogsView.h"
#include "idms/ui/MonitorView.h"
#include "idms/ui/ReportsView.h"
#include "idms/ui/TestRunnerView.h"
#include "idms/ui/UiPostMessageBridge.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// ---------------------------------------------------------------------------
// Primary dark industrial SCADA frame (genuine MFC CFrameWndEx).
// Hosts menu bar, RBAC-aware action strip, docked Device Explorer (left),
// docked virtual Alarm Strip (bottom), CMFCTabCtrl central workspace, and
// live telemetry status bar. Zero business logic lives inside this class.
// ---------------------------------------------------------------------------
class CMainFrame : public CFrameWndEx {
public:
    explicit CMainFrame(AppBootstrap& bootstrap);
    ~CMainFrame() override;

    BOOL CreateMainFrame();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnDestroy();
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg void OnTimer(UINT_PTR nIDEvent);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);

    // Custom cross-thread domain event handler (reclaims lParam via unique_ptr).
    afx_msg LRESULT OnDomainEvent(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnRefreshStatus(WPARAM wParam, LPARAM lParam);

    // Command handlers
    afx_msg void OnPollStart();
    afx_msg void OnPollStop();
    afx_msg void OnConnectAll();
    afx_msg void OnDisconnectAll();
    afx_msg void OnAckAll();
    afx_msg void OnRunDemoTest();
    afx_msg void OnExportCsv();
    afx_msg void OnInjectFault();
    afx_msg void OnSwitchUser();
    afx_msg void OnAppExitCmd();
    afx_msg void OnSelectTab(UINT nID);
    afx_msg void OnViewAlarms();
    afx_msg void OnAbout();

    // RBAC-driven command UI guards
    afx_msg void OnUpdatePollStart(CCmdUI* pCmdUI);
    afx_msg void OnUpdatePollStop(CCmdUI* pCmdUI);
    afx_msg void OnUpdateDeviceControl(CCmdUI* pCmdUI);
    afx_msg void OnUpdateAlarmAck(CCmdUI* pCmdUI);
    afx_msg void OnUpdateTestRun(CCmdUI* pCmdUI);
    afx_msg void OnUpdateExport(CCmdUI* pCmdUI);
    afx_msg void OnUpdateFaultInject(CCmdUI* pCmdUI);

    DECLARE_MESSAGE_MAP()

private:
    void BuildMenuBar();
    void BuildActionBar();
    void BuildWorkspaceTabs();
    void LayoutClientControls(int cx, int cy);
    void RefreshAllViews();
    void RefreshStatusBar();
    void SyncActionBarPermissions();
    void UpdateWindowCaption();

    AppBootstrap& bootstrap_;
    UiPostMessageBridge eventBridge_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgPanelBrush_;

    CMenu mainMenu_;
    CRect actionBarRect_;
    std::vector<CButton*> actionButtons_;
    CMFCStatusBar statusBar_;
    CDeviceExplorerPane devicePane_;
    CAlarmStripPane alarmPane_;
    CMFCTabCtrl mainTabs_;
    CDashboardView dashboardView_;
    CDevicesView devicesView_;
    CMonitorView monitorView_;
    CAlarmsView alarmsView_;
    CTestRunnerView testRunnerView_;
    CLogsView logsView_;
    CReportsView reportsView_;
    CConfigAndAdminView configView_;

    // Individual buttons owned directly for clean teardown
    CButton btnPollStart_;
    CButton btnPollStop_;
    CButton btnConnectAll_;
    CButton btnAckAll_;
    CButton btnRunTest_;
    CButton btnFaultInject_;
    CButton btnExportCsv_;
    CButton btnSwitchUser_;

    std::string selectedDeviceId_;
    bool dirtyDevices_;
    bool dirtyAlarms_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_MAIN_FRM_H_
