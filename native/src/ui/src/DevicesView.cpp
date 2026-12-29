#include "idms/ui/DevicesView.h"

#include <cstdlib>
#include <sstream>

#include "idms/domain/Entities.h"
#include "idms/domain/IDevicePorts.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

using idms::domain::Device;
using idms::domain::FaultInjectionSpec;
using idms::domain::FaultInjectionType;
namespace Permissions = idms::domain::Permissions;
using idms::domain::ProtocolType;

namespace {
static const UINT kIdList          = 43001;
static const UINT kIdBtnConnect    = 43002;
static const UINT kIdBtnDisconnect = 43003;
static const UINT kIdBtnMaintOn    = 43004;
static const UINT kIdBtnMaintOff   = 43005;
static const UINT kIdBtnSave       = 43006;
static const UINT kIdBtnDelete     = 43007;
static const UINT kIdBtnInject     = 43008;
static const UINT kIdBtnClear      = 43009;
static const int kBottomPanelH     = 224;
static const int kPad              = 10;
}  // namespace

BEGIN_MESSAGE_MAP(CDevicesView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_NOTIFY(LVN_ITEMCHANGED, kIdList, &CDevicesView::OnListItemChanged)
    ON_NOTIFY(NM_CUSTOMDRAW, kIdList, &CDevicesView::OnListCustomDraw)
    ON_BN_CLICKED(kIdBtnConnect, &CDevicesView::OnConnect)
    ON_BN_CLICKED(kIdBtnDisconnect, &CDevicesView::OnDisconnect)
    ON_BN_CLICKED(kIdBtnMaintOn, &CDevicesView::OnEnterMaint)
    ON_BN_CLICKED(kIdBtnMaintOff, &CDevicesView::OnExitMaint)
    ON_BN_CLICKED(kIdBtnSave, &CDevicesView::OnSaveDevice)
    ON_BN_CLICKED(kIdBtnDelete, &CDevicesView::OnDeleteDevice)
    ON_BN_CLICKED(kIdBtnInject, &CDevicesView::OnInjectFault)
    ON_BN_CLICKED(kIdBtnClear, &CDevicesView::OnClearFaults)
END_MESSAGE_MAP()

CDevicesView::CDevicesView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgPanelBrush_.CreateSolidBrush(ThemeColors::kBgPanel);
    bgInputBrush_.CreateSolidBrush(ThemeColors::kBgInput);
}

BOOL CDevicesView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"Devices", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CDevicesView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    list_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        CRect(kPad, kPad, 880, 260),
        this,
        kIdList);
    list_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    list_.SetBkColor(ThemeColors::kBgPanel);
    list_.SetTextBkColor(ThemeColors::kBgPanel);
    list_.SetTextColor(ThemeColors::kTextPrimary);
    list_.SetFont(&fonts_.Body());

    list_.InsertColumn(0, L"Device ID", LVCFMT_LEFT, 115);
    list_.InsertColumn(1, L"Name", LVCFMT_LEFT, 190);
    list_.InsertColumn(2, L"Protocol", LVCFMT_LEFT, 100);
    list_.InsertColumn(3, L"Endpoint", LVCFMT_LEFT, 165);
    list_.InsertColumn(4, L"Strategy", LVCFMT_LEFT, 85);
    list_.InsertColumn(5, L"Poll (ms)", LVCFMT_RIGHT, 72);
    list_.InsertColumn(6, L"Status", LVCFMT_LEFT, 110);
    list_.InsertColumn(7, L"Fault", LVCFMT_LEFT, 115);
    list_.InsertColumn(8, L"Errors", LVCFMT_RIGHT, 58);

    // Lifecycle buttons
    btnConnect_.Create(L"Connect", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 88, 26), this, kIdBtnConnect);
    btnDisconnect_.Create(L"Disconnect", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 94, 26), this, kIdBtnDisconnect);
    btnEnterMaint_.Create(L"Maintenance ON", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 120, 26), this, kIdBtnMaintOn);
    btnExitMaint_.Create(L"Maintenance OFF", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 120, 26), this, kIdBtnMaintOff);
    btnConnect_.SetFont(&fonts_.SemiBold());
    btnDisconnect_.SetFont(&fonts_.SemiBold());
    btnEnterMaint_.SetFont(&fonts_.SemiBold());
    btnExitMaint_.SetFont(&fonts_.SemiBold());

    // Device CRUD group
    grpDevice_.Create(L"Add / Edit Device Configuration", WS_CHILD | WS_VISIBLE | BS_GROUPBOX, CRect(0, 0, 440, 175), this);
    grpDevice_.SetFont(&fonts_.SemiBold());
    lblId_.Create(L"Device ID:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 80, 20), this);
    lblName_.Create(L"Name:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 80, 20), this);
    lblProto_.Create(L"Protocol:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 80, 20), this);
    lblEndpoint_.Create(L"Endpoint:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 80, 20), this);
    lblInterval_.Create(L"Interval (ms):", WS_CHILD | WS_VISIBLE, CRect(0, 0, 85, 20), this);

    editId_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 130, 23), this, 43101);
    editName_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 180, 23), this, 43102);
    comboProto_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 130, 140), this, 43103);
    comboProto_.AddString(L"MODBUS_TCP");
    comboProto_.AddString(L"SCPI_TCP");
    comboProto_.AddString(L"ANALOG_PLC");
    comboProto_.SetCurSel(0);
    editEndpoint_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 180, 23), this, 43104);
    editInterval_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 80, 23), this, 43105);
    editInterval_.SetWindowTextW(L"500");
    chkSimulated_.Create(L"Use Simulator", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(0, 0, 120, 22), this, 43106);
    chkSimulated_.SetCheck(BST_CHECKED);

    btnSaveDevice_.Create(L"Save Device", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 102, 26), this, kIdBtnSave);
    btnDeleteDevice_.Create(L"Delete Selected", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 118, 26), this, kIdBtnDelete);

    CStatic* dLbls[] = { &lblId_, &lblName_, &lblProto_, &lblEndpoint_, &lblInterval_ };
    for (int i = 0; i < 5; ++i) dLbls[i]->SetFont(&fonts_.Body());
    editId_.SetFont(&fonts_.Body());
    editName_.SetFont(&fonts_.Body());
    comboProto_.SetFont(&fonts_.Body());
    editEndpoint_.SetFont(&fonts_.Body());
    editInterval_.SetFont(&fonts_.Body());
    chkSimulated_.SetFont(&fonts_.Body());
    btnSaveDevice_.SetFont(&fonts_.SemiBold());
    btnDeleteDevice_.SetFont(&fonts_.SemiBold());

    // Fault Injection group
    grpFault_.Create(L"Hardware Simulator Fault Injection", WS_CHILD | WS_VISIBLE | BS_GROUPBOX, CRect(0, 0, 380, 175), this);
    grpFault_.SetFont(&fonts_.SemiBold());
    lblFaultType_.Create(L"Fault Type:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 85, 20), this);
    lblFaultMetric_.Create(L"Metric Key:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 85, 20), this);
    lblFaultMag_.Create(L"Magnitude:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 85, 20), this);
    lblFaultPolls_.Create(L"Polls (0=stay):", WS_CHILD | WS_VISIBLE, CRect(0, 0, 90, 20), this);

    comboFaultType_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 150, 180), this, 43201);
    comboFaultType_.AddString(L"SPIKE");
    comboFaultType_.AddString(L"FREEZE_FLATLINE");
    comboFaultType_.AddString(L"DRIFT");
    comboFaultType_.AddString(L"LATENCY");
    comboFaultType_.AddString(L"TIMEOUT");
    comboFaultType_.AddString(L"HARD_DISCONNECT");
    comboFaultType_.SetCurSel(0);
    editFaultMetric_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 150, 23), this, 43202);
    editFaultMag_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 90, 23), this, 43203);
    editFaultMag_.SetWindowTextW(L"35.0");
    editFaultPolls_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 70, 23), this, 43204);
    editFaultPolls_.SetWindowTextW(L"8");
    btnInjectFault_.Create(L"Inject Fault", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 104, 26), this, kIdBtnInject);
    btnClearFaults_.Create(L"Clear Faults", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 104, 26), this, kIdBtnClear);

    lblFaultType_.SetFont(&fonts_.Body());
    lblFaultMetric_.SetFont(&fonts_.Body());
    lblFaultMag_.SetFont(&fonts_.Body());
    lblFaultPolls_.SetFont(&fonts_.Body());
    comboFaultType_.SetFont(&fonts_.Body());
    editFaultMetric_.SetFont(&fonts_.Body());
    editFaultMag_.SetFont(&fonts_.Body());
    editFaultPolls_.SetFont(&fonts_.Body());
    btnInjectFault_.SetFont(&fonts_.SemiBold());
    btnClearFaults_.SetFont(&fonts_.SemiBold());

    RefreshDevices();
    SyncPermissions();
    return 0;
}

void CDevicesView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(list_.GetSafeHwnd())) {
        return;
    }

    const int listH = (cy > kBottomPanelH + 60) ? (cy - kBottomPanelH - 2 * kPad) : 100;
    list_.MoveWindow(kPad, kPad, (cx > 2 * kPad) ? (cx - 2 * kPad) : 100, listH);

    int yTop = kPad + listH + 8;
    btnConnect_.MoveWindow(kPad, yTop, 88, 26);
    btnDisconnect_.MoveWindow(kPad + 94, yTop, 94, 26);
    btnEnterMaint_.MoveWindow(kPad + 194, yTop, 120, 26);
    btnExitMaint_.MoveWindow(kPad + 320, yTop, 120, 26);

    const int grpY = yTop + 34;
    const int grpH = 172;
    const int availW = (cx > 3 * kPad) ? (cx - 3 * kPad) : 600;
    const int leftW = static_cast<int>(availW * 0.56);
    const int rightX = kPad + leftW + kPad;
    const int rightW = availW - leftW;

    grpDevice_.MoveWindow(kPad, grpY, leftW, grpH);
    const int lx = kPad + 14;
    lblId_.MoveWindow(lx, grpY + 28, 72, 20);
    editId_.MoveWindow(lx + 74, grpY + 25, 130, 23);
    lblProto_.MoveWindow(lx + 218, grpY + 28, 60, 20);
    comboProto_.MoveWindow(lx + 280, grpY + 25, (leftW > 420 ? leftW - 306 : 110), 140);

    lblName_.MoveWindow(lx, grpY + 58, 72, 20);
    editName_.MoveWindow(lx + 74, grpY + 55, (leftW > 220 ? leftW - 102 : 120), 23);

    lblEndpoint_.MoveWindow(lx, grpY + 88, 72, 20);
    editEndpoint_.MoveWindow(lx + 74, grpY + 85, 175, 23);
    lblInterval_.MoveWindow(lx + 260, grpY + 88, 78, 20);
    editInterval_.MoveWindow(lx + 340, grpY + 85, 68, 23);

    chkSimulated_.MoveWindow(lx, grpY + 116, 120, 22);
    btnSaveDevice_.MoveWindow(lx, grpY + 140, 106, 26);
    btnDeleteDevice_.MoveWindow(lx + 114, grpY + 140, 118, 26);

    grpFault_.MoveWindow(rightX, grpY, rightW, grpH);
    const int rx = rightX + 14;
    const int rw = (rightW > 140) ? (rightW - 122) : 80;
    lblFaultType_.MoveWindow(rx, grpY + 28, 86, 20);
    comboFaultType_.MoveWindow(rx + 90, grpY + 25, rw, 160);
    lblFaultMetric_.MoveWindow(rx, grpY + 58, 86, 20);
    editFaultMetric_.MoveWindow(rx + 90, grpY + 55, rw, 23);
    lblFaultMag_.MoveWindow(rx, grpY + 88, 86, 20);
    editFaultMag_.MoveWindow(rx + 90, grpY + 85, 92, 23);
    lblFaultPolls_.MoveWindow(rx, grpY + 116, 90, 20);
    editFaultPolls_.MoveWindow(rx + 90, grpY + 113, 72, 23);
    btnInjectFault_.MoveWindow(rx, grpY + 140, 104, 26);
    btnClearFaults_.MoveWindow(rx + 112, grpY + 140, 104, 26);
}

BOOL CDevicesView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CDevicesView::OnCtlColor(CDC* pDC, CWnd* /*pWnd*/, UINT nCtlColor) {
    if (nCtlColor == CTLCOLOR_EDIT) {
        pDC->SetBkColor(ThemeColors::kBgInput);
        pDC->SetTextColor(ThemeColors::kTextPrimary);
        return static_cast<HBRUSH>(bgInputBrush_.GetSafeHandle());
    }
    if (nCtlColor == CTLCOLOR_STATIC) {
        pDC->SetBkColor(ThemeColors::kBgWindow);
        pDC->SetTextColor(ThemeColors::kTextPrimary);
        return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
    }
    return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
}

void CDevicesView::RefreshDevices() {
    if (!::IsWindow(list_.GetSafeHwnd())) {
        return;
    }
    const std::string prevSelected = GetSelectedDeviceId();
    snapshots_ = bootstrap_.Devices().GetSnapshots();

    list_.SetRedraw(FALSE);
    list_.DeleteAllItems();
    int restoreIdx = -1;
    for (int i = 0; i < static_cast<int>(snapshots_.size()); ++i) {
        const auto& s = snapshots_[static_cast<std::size_t>(i)];
        list_.InsertItem(i, ToCString(s.config.deviceId));
        list_.SetItemText(i, 1, ToCString(s.config.name));
        list_.SetItemText(i, 2, ToCString(idms::domain::ProtocolTypeToString(s.config.protocolType)));
        list_.SetItemText(i, 3, ToCString(s.config.endpoint));
        list_.SetItemText(i, 4, ToCString(s.config.pollStrategy));
        std::ostringstream intOss;
        intOss << s.config.pollIntervalMs;
        list_.SetItemText(i, 5, ToCString(intOss.str()));
        list_.SetItemText(i, 6, ToCString(idms::domain::DeviceStatusToString(s.status)));
        list_.SetItemText(i, 7, ToCString(idms::domain::FaultInjectionTypeToString(s.activeFault)));
        std::ostringstream errOss;
        errOss << s.consecutiveErrors;
        list_.SetItemText(i, 8, ToCString(errOss.str()));
        if (s.config.deviceId == prevSelected) {
            restoreIdx = i;
        }
    }
    if (restoreIdx >= 0) {
        list_.SetItemState(restoreIdx, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    } else if (!snapshots_.empty()) {
        list_.SetItemState(0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    list_.SetRedraw(TRUE);
    list_.Invalidate(FALSE);
}

void CDevicesView::SelectDeviceById(const std::string& deviceId) {
    for (int i = 0; i < static_cast<int>(snapshots_.size()); ++i) {
        if (snapshots_[static_cast<std::size_t>(i)].config.deviceId == deviceId) {
            list_.SetItemState(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            list_.EnsureVisible(i, FALSE);
            PopulateFormFromSelected();
            break;
        }
    }
}

std::string CDevicesView::GetSelectedDeviceId() const {
    const int sel = list_.GetNextItem(-1, LVNI_SELECTED);
    if (sel < 0 || static_cast<std::size_t>(sel) >= snapshots_.size()) {
        return std::string();
    }
    return snapshots_[static_cast<std::size_t>(sel)].config.deviceId;
}

void CDevicesView::PopulateFormFromSelected() {
    const int sel = list_.GetNextItem(-1, LVNI_SELECTED);
    if (sel < 0 || static_cast<std::size_t>(sel) >= snapshots_.size()) {
        return;
    }
    const auto& dev = snapshots_[static_cast<std::size_t>(sel)].config;
    editId_.SetWindowTextW(ToCString(dev.deviceId));
    editName_.SetWindowTextW(ToCString(dev.name));
    editEndpoint_.SetWindowTextW(ToCString(dev.endpoint));
    std::ostringstream oss;
    oss << dev.pollIntervalMs;
    editInterval_.SetWindowTextW(ToCString(oss.str()));
    comboProto_.SetCurSel(static_cast<int>(dev.protocolType));
    chkSimulated_.SetCheck(dev.isSimulated ? BST_CHECKED : BST_UNCHECKED);
}

void CDevicesView::SyncPermissions() {
    const auto& auth = bootstrap_.Auth();
    const bool canCtrl = auth.HasPermission(Permissions::kDeviceControl);
    const bool canWrite = auth.HasPermission(Permissions::kDeviceWrite);
    const bool canFault = auth.HasPermission(Permissions::kFaultInject);

    btnConnect_.EnableWindow(canCtrl);
    btnDisconnect_.EnableWindow(canCtrl);
    btnEnterMaint_.EnableWindow(canCtrl);
    btnExitMaint_.EnableWindow(canCtrl);
    btnSaveDevice_.EnableWindow(canWrite);
    btnDeleteDevice_.EnableWindow(canWrite);
    btnInjectFault_.EnableWindow(canFault);
    btnClearFaults_.EnableWindow(canFault);
}

void CDevicesView::OnListItemChanged(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* nm = reinterpret_cast<LPNMLISTVIEW>(pNMHDR);
    if ((nm->uChanged & LVIF_STATE) && (nm->uNewState & LVIS_SELECTED)) {
        PopulateFormFromSelected();
    }
    *pResult = 0;
}

void CDevicesView::OnListCustomDraw(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* cd = reinterpret_cast<LPNMLVCUSTOMDRAW>(pNMHDR);
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        *pResult = CDRF_NOTIFYSUBITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
        const std::size_t row = static_cast<std::size_t>(cd->nmcd.dwItemSpec);
        cd->clrTextBk = (row % 2U == 0U) ? ThemeColors::kBgPanel : ThemeColors::kBgSurface;
        cd->clrText = ThemeColors::kTextPrimary;
        if (row < snapshots_.size()) {
            if (cd->iSubItem == 6) {
                cd->clrText = ColorForDeviceStatus(snapshots_[row].status);
            } else if (cd->iSubItem == 7 && snapshots_[row].activeFault != FaultInjectionType::None) {
                cd->clrText = ThemeColors::kStatusRed;
            }
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    *pResult = CDRF_DODEFAULT;
}

void CDevicesView::OnConnect() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;
    auto res = bootstrap_.Devices().ConnectDevice(id);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Connect Device", MB_ICONWARNING | MB_OK);
    }
    RefreshDevices();
}

void CDevicesView::OnDisconnect() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;
    bootstrap_.Devices().DisconnectDevice(id);
    RefreshDevices();
}

void CDevicesView::OnEnterMaint() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;
    auto res = bootstrap_.Devices().EnterMaintenance(bootstrap_.Auth(), id);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Maintenance Mode", MB_ICONWARNING | MB_OK);
    }
    RefreshDevices();
}

void CDevicesView::OnExitMaint() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;
    auto res = bootstrap_.Devices().ExitMaintenance(bootstrap_.Auth(), id);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Maintenance Mode", MB_ICONWARNING | MB_OK);
    }
    RefreshDevices();
}

void CDevicesView::OnSaveDevice() {
    CString idStr, nameStr, epStr, intStr;
    editId_.GetWindowTextW(idStr);
    editName_.GetWindowTextW(nameStr);
    editEndpoint_.GetWindowTextW(epStr);
    editInterval_.GetWindowTextW(intStr);

    Device dev;
    dev.deviceId = ToUtf8(idStr);
    dev.name = ToUtf8(nameStr);
    dev.endpoint = ToUtf8(epStr);
    dev.pollIntervalMs = std::atoi(ToUtf8(intStr).c_str());
    if (dev.pollIntervalMs < 100) dev.pollIntervalMs = 100;
    dev.protocolType = static_cast<ProtocolType>(comboProto_.GetCurSel());
    dev.isSimulated = (chkSimulated_.GetCheck() == BST_CHECKED);
    dev.enabled = true;

    // Preserve existing metrics if updating an existing device
    auto existing = bootstrap_.Devices().GetSnapshot(dev.deviceId);
    if (existing.IsOk()) {
        dev.metrics = existing.Value().config.metrics;
        dev.pollStrategy = existing.Value().config.pollStrategy;
        dev.location = existing.Value().config.location;
        dev.firmwareVersion = existing.Value().config.firmwareVersion;
    }

    auto res = bootstrap_.Devices().SaveDevice(bootstrap_.Auth(), dev);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Save Device", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshDevices();
}

void CDevicesView::OnDeleteDevice() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;
    auto res = bootstrap_.Devices().DeleteDevice(bootstrap_.Auth(), id);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Delete Device", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshDevices();
}

void CDevicesView::OnInjectFault() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;

    CString metricStr, magStr, pollsStr;
    editFaultMetric_.GetWindowTextW(metricStr);
    editFaultMag_.GetWindowTextW(magStr);
    editFaultPolls_.GetWindowTextW(pollsStr);

    FaultInjectionSpec spec;
    const int idx = comboFaultType_.GetCurSel();
    spec.type = static_cast<FaultInjectionType>(idx + 1);  // Skips None=0
    spec.metricKey = ToUtf8(metricStr);
    spec.magnitude = std::atof(ToUtf8(magStr).c_str());
    spec.remainingPolls = std::atoi(ToUtf8(pollsStr).c_str());

    auto res = bootstrap_.Devices().InjectFault(bootstrap_.Auth(), id, spec);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Fault Injection", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshDevices();
}

void CDevicesView::OnClearFaults() {
    const std::string id = GetSelectedDeviceId();
    if (id.empty()) return;
    auto res = bootstrap_.Devices().ClearFaults(bootstrap_.Auth(), id);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Clear Faults", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshDevices();
}

}  // namespace ui
}  // namespace idms
