#include "idms/ui/MainFrm.h"

#include <afxdlgs.h>
#include <afxvisualmanagervs2008.h>

#include <cstddef>
#include <ios>
#include <memory>
#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/domain/DomainEvents.h"
#include "idms/domain/Entities.h"
#include "idms/domain/IDevicePorts.h"
#include "idms/domain/IReportExportStrategy.h"
#include "idms/ui/LoginDlg.h"
#include "idms/ui/Resource.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

using idms::domain::DomainEvent;
using idms::domain::DomainEventType;
using idms::domain::FaultInjectionSpec;
using idms::domain::FaultInjectionType;
namespace Permissions = idms::domain::Permissions;
using idms::domain::ReportFormat;

namespace {

static UINT kStatusIndicators[] = {
    ID_SEPARATOR,
    ID_SEPARATOR,
    ID_SEPARATOR,
    ID_SEPARATOR
};

static const int kActionBarHeight = 38;
static const int kPaneUser = 0;
static const int kPaneDevices = 1;
static const int kPaneDatabase = 2;
static const int kPaneThroughput = 3;

}  // namespace

BEGIN_MESSAGE_MAP(CMainFrame, CFrameWndEx)
    ON_WM_CREATE()
    ON_WM_DESTROY()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_TIMER()
    ON_WM_CTLCOLOR()
    ON_MESSAGE(WM_APP_DOMAIN_EVENT, &CMainFrame::OnDomainEvent)
    ON_MESSAGE(WM_APP_REFRESH_STATUS, &CMainFrame::OnRefreshStatus)

    ON_COMMAND(ID_CMD_POLL_START, &CMainFrame::OnPollStart)
    ON_COMMAND(ID_CMD_POLL_STOP, &CMainFrame::OnPollStop)
    ON_COMMAND(ID_CMD_CONNECT_ALL, &CMainFrame::OnConnectAll)
    ON_COMMAND(ID_CMD_DISCONNECT_ALL, &CMainFrame::OnDisconnectAll)
    ON_COMMAND(ID_CMD_ACK_ALL, &CMainFrame::OnAckAll)
    ON_COMMAND(ID_CMD_RUN_TEST, &CMainFrame::OnRunDemoTest)
    ON_COMMAND(ID_CMD_EXPORT_CSV, &CMainFrame::OnExportCsv)
    ON_COMMAND(ID_CMD_FAULT_INJECT, &CMainFrame::OnInjectFault)
    ON_COMMAND(ID_CMD_SWITCH_USER, &CMainFrame::OnSwitchUser)
    ON_COMMAND(ID_CMD_EXIT, &CMainFrame::OnAppExitCmd)
    ON_COMMAND(ID_CMD_ABOUT, &CMainFrame::OnAbout)
    ON_COMMAND_RANGE(ID_CMD_VIEW_DASHBOARD, ID_CMD_VIEW_CONFIG, &CMainFrame::OnSelectTab)
    ON_COMMAND(ID_CMD_VIEW_ALARMS, &CMainFrame::OnViewAlarms)

    ON_UPDATE_COMMAND_UI(ID_CMD_POLL_START, &CMainFrame::OnUpdatePollStart)
    ON_UPDATE_COMMAND_UI(ID_CMD_POLL_STOP, &CMainFrame::OnUpdatePollStop)
    ON_UPDATE_COMMAND_UI(ID_CMD_CONNECT_ALL, &CMainFrame::OnUpdateDeviceControl)
    ON_UPDATE_COMMAND_UI(ID_CMD_DISCONNECT_ALL, &CMainFrame::OnUpdateDeviceControl)
    ON_UPDATE_COMMAND_UI(ID_CMD_ACK_ALL, &CMainFrame::OnUpdateAlarmAck)
    ON_UPDATE_COMMAND_UI(ID_CMD_RUN_TEST, &CMainFrame::OnUpdateTestRun)
    ON_UPDATE_COMMAND_UI(ID_CMD_EXPORT_CSV, &CMainFrame::OnUpdateExport)
    ON_UPDATE_COMMAND_UI(ID_CMD_FAULT_INJECT, &CMainFrame::OnUpdateFaultInject)
END_MESSAGE_MAP()

CMainFrame::CMainFrame(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap),
      eventBridge_(bootstrap.Bus()),
      dashboardView_(bootstrap),
      devicesView_(bootstrap),
      monitorView_(bootstrap),
      alarmsView_(bootstrap),
      testRunnerView_(bootstrap),
      logsView_(bootstrap),
      reportsView_(bootstrap),
      configView_(bootstrap),
      dirtyDevices_(true),
      dirtyAlarms_(true) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgPanelBrush_.CreateSolidBrush(ThemeColors::kBgPanel);
}

CMainFrame::~CMainFrame() {}

BOOL CMainFrame::CreateMainFrame() {
    CRect rect(0, 0, 1440, 860);
    return Create(
        nullptr,
        L"Industrial Device Monitoring & Test Automation Suite",
        WS_OVERLAPPEDWINDOW | FWS_ADDTOTITLE,
        rect);
}

int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CFrameWndEx::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    // Use native Feature Pack docking visual manager
    CMFCVisualManager::SetDefaultManager(RUNTIME_CLASS(CMFCVisualManagerVS2008));
    CDockingManager::SetDockingMode(DT_SMART);
    EnableDocking(CBRS_ALIGN_ANY);

    fonts_.EnsureCreated(this);
    BuildMenuBar();
    BuildActionBar();

    // Status bar
    if (!statusBar_.Create(this, WS_CHILD | WS_VISIBLE | CBRS_BOTTOM, ID_CTRL_STATUSBAR) ||
        !statusBar_.SetIndicators(kStatusIndicators, 4)) {
        return -1;
    }
    statusBar_.SetPaneInfo(kPaneUser, ID_SEPARATOR, SBPS_NORMAL, 260);
    statusBar_.SetPaneInfo(kPaneDevices, ID_SEPARATOR, SBPS_NORMAL, 180);
    statusBar_.SetPaneInfo(kPaneDatabase, ID_SEPARATOR, SBPS_NORMAL, 180);
    statusBar_.SetPaneInfo(kPaneThroughput, ID_SEPARATOR, SBPS_STRETCH, 220);

    // Left-docked Device Explorer
    if (!devicePane_.Create(
            L"Device Explorer",
            this,
            CRect(0, 0, 260, 500),
            TRUE,
            ID_PANE_DEVICE_EXPLORER,
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_LEFT | CBRS_FLOAT_MULTI)) {
        return -1;
    }
    devicePane_.SetSelectionCallback([this](const std::string& deviceId) {
        selectedDeviceId_ = deviceId;
        dashboardView_.SetSelectedDevice(deviceId);
        devicesView_.SelectDeviceById(deviceId);
        monitorView_.SelectDeviceById(deviceId);
        alarmsView_.SetSelectedDevice(deviceId);
        testRunnerView_.SelectDeviceById(deviceId);
    });
    devicePane_.EnableDocking(CBRS_ALIGN_LEFT | CBRS_ALIGN_RIGHT);
    DockPane(&devicePane_);

    // Bottom-docked Alarm Strip (virtual CListCtrl)
    if (!alarmPane_.Create(
            L"Active Alarms",
            this,
            CRect(0, 0, 900, 170),
            TRUE,
            ID_PANE_ALARM_STRIP,
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | CBRS_BOTTOM | CBRS_FLOAT_MULTI)) {
        return -1;
    }
    alarmPane_.EnableDocking(CBRS_ALIGN_BOTTOM | CBRS_ALIGN_TOP);
    DockPane(&alarmPane_);

    // Central tabbed workspace
    if (!mainTabs_.Create(
            CMFCTabCtrl::STYLE_FLAT,
            CRect(0, kActionBarHeight, 800, 500),
            this,
            ID_CTRL_MAIN_TABS,
            CMFCTabCtrl::LOCATION_TOP)) {
        return -1;
    }
    mainTabs_.SetTabBorderSize(1);
    mainTabs_.SetActiveTabColor(ThemeColors::kAccentBlue);
    mainTabs_.SetActiveTabTextColor(ThemeColors::kTextPrimary);
    mainTabs_.SetFont(&fonts_.SemiBold());
    BuildWorkspaceTabs();

    // Wire cross-thread EventBus -> WM_APP_DOMAIN_EVENT bridge
    eventBridge_.Attach(GetSafeHwnd());

    // 1 Hz UI consolidation timer + 5 Hz live chart refresh timer
    SetTimer(ID_TIMER_UI_TICK, 1000U, nullptr);
    SetTimer(ID_TIMER_CHART_TICK, 200U, nullptr);

    UpdateWindowCaption();
    SyncActionBarPermissions();
    RefreshAllViews();
    RecalcLayout();

    CRect client;
    GetClientRect(&client);
    LayoutClientControls(client.Width(), client.Height());
    return 0;
}

void CMainFrame::BuildMenuBar() {
    mainMenu_.CreateMenu();

    CMenu fileMenu;
    fileMenu.CreatePopupMenu();
    fileMenu.AppendMenuW(MF_STRING, ID_CMD_SWITCH_USER, L"&Switch User...");
    fileMenu.AppendMenuW(MF_SEPARATOR);
    fileMenu.AppendMenuW(MF_STRING, ID_CMD_EXIT, L"E&xit");

    CMenu devMenu;
    devMenu.CreatePopupMenu();
    devMenu.AppendMenuW(MF_STRING, ID_CMD_CONNECT_ALL, L"&Connect All Enabled");
    devMenu.AppendMenuW(MF_STRING, ID_CMD_DISCONNECT_ALL, L"&Disconnect All");
    devMenu.AppendMenuW(MF_SEPARATOR);
    devMenu.AppendMenuW(MF_STRING, ID_CMD_FAULT_INJECT, L"&Inject Spike Fault (Selected)");

    CMenu monMenu;
    monMenu.CreatePopupMenu();
    monMenu.AppendMenuW(MF_STRING, ID_CMD_POLL_START, L"&Start Polling");
    monMenu.AppendMenuW(MF_STRING, ID_CMD_POLL_STOP, L"S&top Polling");

    CMenu alarmMenu;
    alarmMenu.CreatePopupMenu();
    alarmMenu.AppendMenuW(MF_STRING, ID_CMD_ACK_ALL, L"&Acknowledge All Active");

    CMenu testMenu;
    testMenu.CreatePopupMenu();
    testMenu.AppendMenuW(MF_STRING, ID_CMD_RUN_TEST, L"&Run Demo Sequence on Selected");

    CMenu reportMenu;
    reportMenu.CreatePopupMenu();
    reportMenu.AppendMenuW(MF_STRING, ID_CMD_EXPORT_CSV, L"&Export Alarm Summary (CSV)...");

    CMenu viewMenu;
    viewMenu.CreatePopupMenu();
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_DASHBOARD, L"&Dashboard");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_DEVICES, L"D&evices");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_MONITOR, L"&Real-Time Monitor");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_ALARMS, L"&Alarms && Rules");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_TESTS, L"&Test Runner");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_LOGS, L"&Diagnostics Log");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_REPORTS, L"Re&ports");
    viewMenu.AppendMenuW(MF_STRING, ID_CMD_VIEW_CONFIG, L"&Config & Admin");

    CMenu helpMenu;
    helpMenu.CreatePopupMenu();
    helpMenu.AppendMenuW(MF_STRING, ID_CMD_ABOUT, L"&About IDMS...");

    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(fileMenu.Detach()), L"&File");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(devMenu.Detach()), L"&Devices");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(monMenu.Detach()), L"&Monitoring");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(alarmMenu.Detach()), L"&Alarms");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(testMenu.Detach()), L"&Tests");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(reportMenu.Detach()), L"&Reports");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(viewMenu.Detach()), L"&View");
    mainMenu_.AppendMenuW(MF_POPUP, reinterpret_cast<UINT_PTR>(helpMenu.Detach()), L"&Help");

    SetMenu(&mainMenu_);
}

void CMainFrame::BuildActionBar() {
    struct BtnSpec {
        CButton* btn;
        UINT id;
        const wchar_t* caption;
        int width;
    };
    const BtnSpec specs[] = {
        { &btnPollStart_,   ID_CMD_POLL_START,   L"Start Polling",  102 },
        { &btnPollStop_,    ID_CMD_POLL_STOP,    L"Stop Polling",   96  },
        { &btnConnectAll_,  ID_CMD_CONNECT_ALL,  L"Connect All",    92  },
        { &btnAckAll_,      ID_CMD_ACK_ALL,      L"Ack All Alarms", 108 },
        { &btnRunTest_,     ID_CMD_RUN_TEST,     L"Run Test",       84  },
        { &btnFaultInject_, ID_CMD_FAULT_INJECT, L"Inject Fault",   96  },
        { &btnExportCsv_,   ID_CMD_EXPORT_CSV,   L"Export CSV",     90  },
        { &btnSwitchUser_,  ID_CMD_SWITCH_USER,  L"Switch User",    94  }
    };

    int x = 10;
    const int y = 6;
    const int h = 26;
    for (std::size_t i = 0U; i < (sizeof(specs) / sizeof(specs[0])); ++i) {
        specs[i].btn->Create(
            specs[i].caption,
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | BS_PUSHBUTTON,
            CRect(x, y, x + specs[i].width, y + h),
            this,
            specs[i].id);
        specs[i].btn->SetFont(&fonts_.SemiBold());
        actionButtons_.push_back(specs[i].btn);
        x += specs[i].width + 6;
    }
}

void CMainFrame::BuildWorkspaceTabs() {
    auto addRealTab = [this](CWnd& view, const CString& label) {
        const int idx = mainTabs_.GetTabsNum();
        mainTabs_.AddTab(&view, label, static_cast<UINT>(idx));
        mainTabs_.SetTabBkColor(idx, ThemeColors::kBgPanel);
    };

    dashboardView_.CreateView(&mainTabs_, ID_VIEW_DASHBOARD);
    addRealTab(dashboardView_, L"Dashboard");

    devicesView_.CreateView(&mainTabs_, ID_VIEW_DEVICES);
    addRealTab(devicesView_, L"Devices");

    monitorView_.CreateView(&mainTabs_, ID_VIEW_MONITOR);
    addRealTab(monitorView_, L"Real-Time Monitor");

    alarmsView_.CreateView(&mainTabs_, ID_VIEW_ALARMS);
    addRealTab(alarmsView_, L"Alarms");

    testRunnerView_.CreateView(&mainTabs_, ID_VIEW_TESTS);
    addRealTab(testRunnerView_, L"Test Runner");

    logsView_.CreateView(&mainTabs_, ID_VIEW_LOGS);
    addRealTab(logsView_, L"Diagnostics Log");

    reportsView_.CreateView(&mainTabs_, ID_VIEW_REPORTS);
    addRealTab(reportsView_, L"Reports");

    configView_.CreateView(&mainTabs_, ID_VIEW_CONFIG);
    addRealTab(configView_, L"Config & Admin");

    mainTabs_.SetActiveTab(0);
}

void CMainFrame::LayoutClientControls(int cx, int cy) {
    if (!::IsWindow(mainTabs_.GetSafeHwnd())) {
        return;
    }

    // Reserve space above dockable/status bars handled by CFrameWndEx frame border
    CRect inner;
    RepositionBars(AFX_IDW_CONTROLBAR_FIRST, AFX_IDW_CONTROLBAR_LAST, ID_CTRL_MAIN_TABS, reposQuery, &inner);

    if (inner.IsRectEmpty()) {
        inner.SetRect(0, 0, cx, cy);
    }

    const int barH = kActionBarHeight;
    actionBarRect_.SetRect(inner.left, inner.top, inner.right, inner.top + barH);

    int x = inner.left + 10;
    const int y = inner.top + 6;
    for (std::size_t i = 0U; i < actionButtons_.size(); ++i) {
        if (::IsWindow(actionButtons_[i]->GetSafeHwnd())) {
            CRect br;
            actionButtons_[i]->GetWindowRect(&br);
            actionButtons_[i]->MoveWindow(x, y, br.Width(), 26);
            x += br.Width() + 6;
        }
    }

    mainTabs_.MoveWindow(
        inner.left,
        inner.top + barH,
        inner.Width(),
        (inner.Height() > barH) ? (inner.Height() - barH) : 0);
    InvalidateRect(&actionBarRect_, TRUE);
}

void CMainFrame::OnSize(UINT nType, int cx, int cy) {
    CFrameWndEx::OnSize(nType, cx, cy);
    LayoutClientControls(cx, cy);
}

BOOL CMainFrame::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    if (!actionBarRect_.IsRectEmpty()) {
        pDC->FillRect(&actionBarRect_, &bgPanelBrush_);
        CPen borderPen(PS_SOLID, 1, ThemeColors::kBorder);
        CPen* oldPen = pDC->SelectObject(&borderPen);
        pDC->MoveTo(actionBarRect_.left, actionBarRect_.bottom - 1);
        pDC->LineTo(actionBarRect_.right, actionBarRect_.bottom - 1);
        pDC->SelectObject(oldPen);
    }
    return TRUE;
}

HBRUSH CMainFrame::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor) {
    if (nCtlColor == CTLCOLOR_STATIC) {
        pDC->SetBkColor(ThemeColors::kBgWindow);
        pDC->SetTextColor(ThemeColors::kTextPrimary);
        return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
    }
    return CFrameWndEx::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CMainFrame::OnDestroy() {
    KillTimer(ID_TIMER_UI_TICK);
    KillTimer(ID_TIMER_CHART_TICK);
    eventBridge_.Detach();
    CFrameWndEx::OnDestroy();
}

void CMainFrame::OnTimer(UINT_PTR nIDEvent) {
    if (nIDEvent == ID_TIMER_CHART_TICK) {
        const int active = mainTabs_.GetActiveTab();
        if (active == 0) {
            dashboardView_.RefreshChart();
        } else if (active == 2) {
            monitorView_.RefreshChart();
        }
        return;
    }
    if (nIDEvent == ID_TIMER_UI_TICK) {
        if (dirtyDevices_) {
            devicePane_.RefreshDevices(bootstrap_.Devices().GetSnapshots());
            devicesView_.RefreshDevices();
            monitorView_.RefreshDevicesList();
            testRunnerView_.RefreshSelectors();
            reportsView_.RefreshDevicesList();
            dirtyDevices_ = false;
        }
        if (dirtyAlarms_) {
            auto alarmsRes = bootstrap_.Alarms().ListAlarms(false, 200U);
            if (alarmsRes.IsOk()) {
                alarmPane_.RefreshAlarms(alarmsRes.Value());
            }
            alarmsView_.RefreshAlarms();
            dirtyAlarms_ = false;
        }
        dashboardView_.RefreshMetrics();
        if (mainTabs_.GetActiveTab() == 4) {
            testRunnerView_.RefreshRunState();
        } else if (mainTabs_.GetActiveTab() == 5) {
            logsView_.RefreshLogs();
        }
        SyncActionBarPermissions();
        RefreshStatusBar();
    }
    CFrameWndEx::OnTimer(nIDEvent);
}

LRESULT CMainFrame::OnDomainEvent(WPARAM /*wParam*/, LPARAM lParam) {
    // Immediate RAII ownership transfer guarantees zero leaks across all paths.
    std::unique_ptr<DomainEvent> evt(reinterpret_cast<DomainEvent*>(lParam));
    if (!evt) {
        return 0;
    }

    switch (evt->type) {
        case DomainEventType::DeviceStateChanged:
            dirtyDevices_ = true;
            break;
        case DomainEventType::AlarmRaised:
        case DomainEventType::AlarmUpdated:
        case DomainEventType::AlarmCleared:
            dirtyAlarms_ = true;
            dirtyDevices_ = true;
            break;
        case DomainEventType::TestRunUpdated:
        case DomainEventType::TestStepCompleted:
            testRunnerView_.RefreshRunState();
            testRunnerView_.RefreshHistory();
            dashboardView_.RefreshMetrics();
            break;
        case DomainEventType::ConfigChanged:
            configView_.RefreshSettings();
            break;
        case DomainEventType::AuthSessionChanged:
            UpdateWindowCaption();
            SyncActionBarPermissions();
            configView_.RefreshUsers();
            RefreshStatusBar();
            break;
        default:
            break;
    }
    return 0;
}

LRESULT CMainFrame::OnRefreshStatus(WPARAM /*wParam*/, LPARAM /*lParam*/) {
    RefreshAllViews();
    return 0;
}

void CMainFrame::RefreshAllViews() {
    dirtyDevices_ = true;
    dirtyAlarms_ = true;
    devicePane_.RefreshDevices(bootstrap_.Devices().GetSnapshots());
    devicesView_.RefreshDevices();
    monitorView_.RefreshDevicesList();
    testRunnerView_.RefreshSelectors();
    testRunnerView_.RefreshHistory();
    testRunnerView_.RefreshRunState();
    reportsView_.RefreshDevicesList();
    auto alarmsRes = bootstrap_.Alarms().ListAlarms(false, 200U);
    if (alarmsRes.IsOk()) {
        alarmPane_.RefreshAlarms(alarmsRes.Value());
    }
    alarmsView_.RefreshAlarms();
    dashboardView_.RefreshMetrics();
    dashboardView_.RefreshChart();
    logsView_.RefreshLogs();
    configView_.RefreshSettings();
    configView_.RefreshUsers();
    dirtyDevices_ = false;
    dirtyAlarms_ = false;
    RefreshStatusBar();
}

void CMainFrame::RefreshStatusBar() {
    if (!::IsWindow(statusBar_.GetSafeHwnd())) {
        return;
    }
    const auto session = bootstrap_.Auth().GetCurrentSession();
    std::ostringstream userOss;
    userOss << "User: " << (session.authenticated ? session.username : "None")
            << " (" << (session.authenticated ? session.roleName : "Guest") << ")";
    statusBar_.SetPaneText(kPaneUser, ToCString(userOss.str()));

    const auto snaps = bootstrap_.Devices().GetSnapshots();
    std::size_t online = 0U;
    for (std::size_t i = 0U; i < snaps.size(); ++i) {
        if (snaps[i].status == idms::domain::DeviceStatus::Online ||
            snaps[i].status == idms::domain::DeviceStatus::Warning) {
            ++online;
        }
    }
    std::ostringstream devOss;
    devOss << "Devices Online: " << online << " / " << snaps.size();
    statusBar_.SetPaneText(kPaneDevices, ToCString(devOss.str()));

    statusBar_.SetPaneText(kPaneDatabase, bootstrap_.IsDbOpen() ? L"SQLite: WAL OK" : L"SQLite: CLOSED");

    std::ostringstream rateOss;
    rateOss.precision(1);
    rateOss << std::fixed
            << (bootstrap_.Monitoring().IsRunning() ? "Polling: ON | " : "Polling: PAUSED | ")
            << bootstrap_.Monitoring().SamplesPerSecond() << " samp/s";
    statusBar_.SetPaneText(kPaneThroughput, ToCString(rateOss.str()));
}

void CMainFrame::SyncActionBarPermissions() {
    const auto& auth = bootstrap_.Auth();
    const bool canControl = auth.HasPermission(Permissions::kDeviceControl);
    const bool canAck = auth.HasPermission(Permissions::kAlarmAck);
    const bool canTest = auth.HasPermission(Permissions::kTestRun);
    const bool canFault = auth.HasPermission(Permissions::kFaultInject);
    const bool canExport = auth.HasPermission(Permissions::kReportExport);
    const bool polling = bootstrap_.Monitoring().IsRunning();

    btnPollStart_.EnableWindow(canControl && !polling);
    btnPollStop_.EnableWindow(canControl && polling);
    btnConnectAll_.EnableWindow(canControl);
    btnAckAll_.EnableWindow(canAck);
    btnRunTest_.EnableWindow(canTest);
    btnFaultInject_.EnableWindow(canFault);
    btnExportCsv_.EnableWindow(canExport);
    btnSwitchUser_.EnableWindow(TRUE);
    devicesView_.SyncPermissions();
    alarmsView_.SyncPermissions();
    testRunnerView_.SyncPermissions();
    reportsView_.SyncPermissions();
    configView_.SyncPermissions();
}

void CMainFrame::UpdateWindowCaption() {
    const auto session = bootstrap_.Auth().GetCurrentSession();
    std::string title = "Industrial Device Monitoring & Test Automation Suite";
    if (session.authenticated) {
        title += "  —  " + session.displayName + " [" + session.roleName + "]";
    }
    SetWindowTextW(ToCString(title));
}

// ---------------------------------------------------------------------------
// Commands (strictly delegated to Application layer services)
// ---------------------------------------------------------------------------
void CMainFrame::OnPollStart() {
    if (!bootstrap_.Auth().HasPermission(Permissions::kDeviceControl)) {
        return;
    }
    bootstrap_.Monitoring().Start();
    SyncActionBarPermissions();
    RefreshStatusBar();
}

void CMainFrame::OnPollStop() {
    if (!bootstrap_.Auth().HasPermission(Permissions::kDeviceControl)) {
        return;
    }
    bootstrap_.Monitoring().Stop();
    SyncActionBarPermissions();
    RefreshStatusBar();
}

void CMainFrame::OnConnectAll() {
    if (!bootstrap_.Auth().HasPermission(Permissions::kDeviceControl)) {
        return;
    }
    bootstrap_.Devices().ConnectAllEnabled();
    RefreshAllViews();
}

void CMainFrame::OnDisconnectAll() {
    if (!bootstrap_.Auth().HasPermission(Permissions::kDeviceControl)) {
        return;
    }
    bootstrap_.Devices().DisconnectAll();
    RefreshAllViews();
}

void CMainFrame::OnAckAll() {
    auto res = bootstrap_.Alarms().AcknowledgeAllActive(
        bootstrap_.Auth(), "Acknowledged via Main Frame Action Bar");
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Acknowledge Alarms", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshAllViews();
}

void CMainFrame::OnRunDemoTest() {
    std::string targetId = selectedDeviceId_.empty() ? devicePane_.GetSelectedDeviceId() : selectedDeviceId_;
    if (targetId.empty()) {
        const auto snaps = bootstrap_.Devices().GetSnapshots();
        if (!snaps.empty()) {
            targetId = snaps.front().config.deviceId;
        }
    }
    if (targetId.empty()) {
        MessageBoxW(L"No target device available.", L"Test Runner", MB_ICONINFORMATION | MB_OK);
        return;
    }

    auto seqRes = bootstrap_.TestEngine().ListSequences();
    if (seqRes.IsError() || seqRes.Value().empty()) {
        MessageBoxW(L"No test sequences available.", L"Test Runner", MB_ICONWARNING | MB_OK);
        return;
    }

    const std::string seqId = seqRes.Value().front().sequenceId;
    auto runRes = bootstrap_.TestEngine().StartRun(bootstrap_.Auth(), seqId, targetId);
    if (runRes.IsError()) {
        MessageBoxW(ToCString(runRes.GetError().message), L"Test Runner", MB_ICONWARNING | MB_OK);
        return;
    }
    mainTabs_.SetActiveTab(4);
    MessageBoxW(
        ToCString("Started automated test run: " + runRes.Value() + "\nTarget device: " + targetId),
        L"Test Execution Started",
        MB_ICONINFORMATION | MB_OK);
}

void CMainFrame::OnExportCsv() {
    if (!bootstrap_.Auth().HasPermission(Permissions::kReportExport)) {
        MessageBoxW(L"Permission denied: REPORT_EXPORT required.", L"Export Report", MB_ICONWARNING | MB_OK);
        return;
    }
    CFileDialog dlg(
        FALSE,
        L"csv",
        L"idms_alarm_summary.csv",
        OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY,
        L"CSV Files (*.csv)|*.csv|All Files (*.*)|*.*||",
        this);
    if (dlg.DoModal() != IDOK) {
        return;
    }

    const std::int64_t nowMs = idms::core::NowEpochMs();
    const std::int64_t dayMs = 24LL * 60LL * 60LL * 1000LL;
    auto reportRes = bootstrap_.Reporting().BuildAlarmSummaryReport(nowMs - dayMs, nowMs, true, 500U);
    if (reportRes.IsError()) {
        MessageBoxW(ToCString(reportRes.GetError().message), L"Export Report", MB_ICONERROR | MB_OK);
        return;
    }
    const std::string pathUtf8 = ToUtf8(dlg.GetPathName());
    auto expRes = bootstrap_.Reporting().ExportToFile(
        bootstrap_.Auth(), reportRes.Value(), ReportFormat::Csv, pathUtf8);
    if (expRes.IsError()) {
        MessageBoxW(ToCString(expRes.GetError().message), L"Export Report", MB_ICONERROR | MB_OK);
        return;
    }
    MessageBoxW(L"Alarm summary report exported successfully.", L"Export Complete", MB_ICONINFORMATION | MB_OK);
}

void CMainFrame::OnInjectFault() {
    std::string targetId = selectedDeviceId_.empty() ? devicePane_.GetSelectedDeviceId() : selectedDeviceId_;
    if (targetId.empty()) {
        const auto snaps = bootstrap_.Devices().GetSnapshots();
        if (!snaps.empty()) {
            targetId = snaps.front().config.deviceId;
        }
    }
    if (targetId.empty()) {
        return;
    }

    FaultInjectionSpec spec;
    spec.type = FaultInjectionType::Spike;
    spec.magnitude = 35.0;
    spec.remainingPolls = 5;
    auto res = bootstrap_.Devices().InjectFault(bootstrap_.Auth(), targetId, spec);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Fault Injection", MB_ICONWARNING | MB_OK);
        return;
    }
    MessageBoxW(
        ToCString("Injected +35.0 spike fault on " + targetId + " (5 polls)."),
        L"Fault Injection",
        MB_ICONINFORMATION | MB_OK);
}

void CMainFrame::OnSwitchUser() {
    bootstrap_.Auth().Logout();
    CLoginDlg loginDlg(bootstrap_.Auth());
    if (loginDlg.DoModal(this) != IDOK) {
        PostMessageW(WM_CLOSE, 0, 0);
        return;
    }
    UpdateWindowCaption();
    SyncActionBarPermissions();
    RefreshStatusBar();
}

void CMainFrame::OnAppExitCmd() {
    PostMessageW(WM_CLOSE, 0, 0);
}

void CMainFrame::OnSelectTab(UINT nID) {
    int tabIndex = -1;
    switch (nID) {
        case ID_CMD_VIEW_DASHBOARD: tabIndex = 0; break;
        case ID_CMD_VIEW_DEVICES:   tabIndex = 1; break;
        case ID_CMD_VIEW_MONITOR:   tabIndex = 2; break;
        case ID_CMD_VIEW_ALARMS:    tabIndex = 3; break;
        case ID_CMD_VIEW_TESTS:     tabIndex = 4; break;
        case ID_CMD_VIEW_LOGS:      tabIndex = 5; break;
        case ID_CMD_VIEW_REPORTS:   tabIndex = 6; break;
        case ID_CMD_VIEW_CONFIG:    tabIndex = 7; break;
        default: break;
    }
    if (tabIndex >= 0 && tabIndex < mainTabs_.GetTabsNum()) {
        mainTabs_.SetActiveTab(tabIndex);
    }
}

void CMainFrame::OnViewAlarms() {
    OnSelectTab(ID_CMD_VIEW_ALARMS);
}

void CMainFrame::OnAbout() {
    CString msg;
    msg.Format(
        L"Industrial Device Monitoring & Test Automation Suite\n"
        L"Native C++11 / MFC / Win32 / SQLite (WAL)\n\n"
        L"Database: %s",
        ToCString(bootstrap_.GetDatabasePath()).GetString());
    MessageBoxW(msg, L"About IDMS", MB_ICONINFORMATION | MB_OK);
}

// ---------------------------------------------------------------------------
// RBAC ON_UPDATE_COMMAND_UI Guards
// ---------------------------------------------------------------------------
void CMainFrame::OnUpdatePollStart(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kDeviceControl) &&
                   !bootstrap_.Monitoring().IsRunning());
}

void CMainFrame::OnUpdatePollStop(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kDeviceControl) &&
                   bootstrap_.Monitoring().IsRunning());
}

void CMainFrame::OnUpdateDeviceControl(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kDeviceControl));
}

void CMainFrame::OnUpdateAlarmAck(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kAlarmAck));
}

void CMainFrame::OnUpdateTestRun(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kTestRun));
}

void CMainFrame::OnUpdateExport(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kReportExport));
}

void CMainFrame::OnUpdateFaultInject(CCmdUI* pCmdUI) {
    pCmdUI->Enable(bootstrap_.Auth().HasPermission(Permissions::kFaultInject));
}

}  // namespace ui
}  // namespace idms
