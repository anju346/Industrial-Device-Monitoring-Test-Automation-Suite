#include "idms/ui/AlarmsView.h"

#include <cwchar>
#include <iomanip>
#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

using idms::domain::AlarmSeverity;
namespace Permissions = idms::domain::Permissions;

namespace {
static const UINT kIdChkCleared  = 45001;
static const UINT kIdBtnRefresh  = 45002;
static const UINT kIdEditAckNote = 45003;
static const UINT kIdBtnAckSel   = 45004;
static const UINT kIdBtnAckAll   = 45005;
static const UINT kIdAlarmList   = 45006;
static const UINT kIdRuleList    = 45007;
static const int kTopBarH        = 40;
static const int kRulesPanelH    = 170;
static const int kPad            = 10;
}  // namespace

BEGIN_MESSAGE_MAP(CAlarmsView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_NOTIFY(LVN_GETDISPINFO, kIdAlarmList, &CAlarmsView::OnGetAlarmDispInfo)
    ON_NOTIFY(NM_CUSTOMDRAW, kIdAlarmList, &CAlarmsView::OnAlarmCustomDraw)
    ON_NOTIFY(LVN_ITEMCHANGED, kIdAlarmList, &CAlarmsView::OnAlarmSelChanged)
    ON_BN_CLICKED(kIdChkCleared, &CAlarmsView::OnFilterChanged)
    ON_BN_CLICKED(kIdBtnRefresh, &CAlarmsView::OnFilterChanged)
    ON_BN_CLICKED(kIdBtnAckSel, &CAlarmsView::OnAckSelected)
    ON_BN_CLICKED(kIdBtnAckAll, &CAlarmsView::OnAckAll)
END_MESSAGE_MAP()

CAlarmsView::CAlarmsView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgInputBrush_.CreateSolidBrush(ThemeColors::kBgInput);
}

BOOL CAlarmsView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"Alarms", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CAlarmsView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    chkShowCleared_.Create(L"Show Cleared", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(0, 0, 110, 22), this, kIdChkCleared);
    btnRefresh_.Create(L"Refresh", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 76, 26), this, kIdBtnRefresh);
    lblAckNote_.Create(L"Ack Note:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 64, 20), this);
    editAckNote_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 220, 23), this, kIdEditAckNote);
    editAckNote_.SetWindowTextW(L"Verified by operator");
    btnAckSelected_.Create(L"Ack Selected", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 96, 26), this, kIdBtnAckSel);
    btnAckAll_.Create(L"Ack All Active", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 102, 26), this, kIdBtnAckAll);

    chkShowCleared_.SetFont(&fonts_.Body());
    btnRefresh_.SetFont(&fonts_.SemiBold());
    lblAckNote_.SetFont(&fonts_.SemiBold());
    editAckNote_.SetFont(&fonts_.Body());
    btnAckSelected_.SetFont(&fonts_.SemiBold());
    btnAckAll_.SetFont(&fonts_.SemiBold());

    alarmList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        CRect(kPad, kTopBarH, 880, 320),
        this,
        kIdAlarmList);
    alarmList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    alarmList_.SetBkColor(ThemeColors::kBgPanel);
    alarmList_.SetTextBkColor(ThemeColors::kBgPanel);
    alarmList_.SetTextColor(ThemeColors::kTextPrimary);
    alarmList_.SetFont(&fonts_.Body());

    alarmList_.InsertColumn(0, L"ID", LVCFMT_RIGHT, 52);
    alarmList_.InsertColumn(1, L"Severity", LVCFMT_LEFT, 82);
    alarmList_.InsertColumn(2, L"State", LVCFMT_LEFT, 105);
    alarmList_.InsertColumn(3, L"Raised (UTC)", LVCFMT_LEFT, 155);
    alarmList_.InsertColumn(4, L"Device", LVCFMT_LEFT, 105);
    alarmList_.InsertColumn(5, L"Metric", LVCFMT_LEFT, 110);
    alarmList_.InsertColumn(6, L"Value", LVCFMT_RIGHT, 80);
    alarmList_.InsertColumn(7, L"Message", LVCFMT_LEFT, 260);
    alarmList_.InsertColumn(8, L"Ack Note", LVCFMT_LEFT, 170);

    lblRulesTitle_.Create(L"Configured Alarm Rules (Selected Device)", WS_CHILD | WS_VISIBLE, CRect(0, 0, 400, 20), this);
    lblRulesTitle_.SetFont(&fonts_.SemiBold());

    ruleList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL,
        CRect(kPad, 340, 880, 500),
        this,
        kIdRuleList);
    ruleList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    ruleList_.SetBkColor(ThemeColors::kBgPanel);
    ruleList_.SetTextBkColor(ThemeColors::kBgPanel);
    ruleList_.SetTextColor(ThemeColors::kTextPrimary);
    ruleList_.SetFont(&fonts_.Body());

    ruleList_.InsertColumn(0, L"Rule ID", LVCFMT_RIGHT, 62);
    ruleList_.InsertColumn(1, L"Metric", LVCFMT_LEFT, 125);
    ruleList_.InsertColumn(2, L"Strategy", LVCFMT_LEFT, 120);
    ruleList_.InsertColumn(3, L"Severity", LVCFMT_LEFT, 85);
    ruleList_.InsertColumn(4, L"Threshold", LVCFMT_RIGHT, 85);
    ruleList_.InsertColumn(5, L"Hysteresis", LVCFMT_RIGHT, 85);
    ruleList_.InsertColumn(6, L"Enabled", LVCFMT_CENTER, 70);
    ruleList_.InsertColumn(7, L"Template", LVCFMT_LEFT, 280);

    RefreshAlarms();
    RefreshRules();
    SyncPermissions();
    return 0;
}

void CAlarmsView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(alarmList_.GetSafeHwnd())) {
        return;
    }

    int x = kPad;
    const int y = 10;
    chkShowCleared_.MoveWindow(x, y + 2, 108, 22); x += 114;
    btnRefresh_.MoveWindow(x, y - 1, 76, 26); x += 92;
    lblAckNote_.MoveWindow(x, y + 3, 62, 20); x += 64;
    editAckNote_.MoveWindow(x, y + 1, 220, 23); x += 228;
    btnAckSelected_.MoveWindow(x, y - 1, 96, 26); x += 102;
    btnAckAll_.MoveWindow(x, y - 1, 104, 26);

    const int w = (cx > 2 * kPad) ? (cx - 2 * kPad) : 100;
    const int alarmH = (cy > kTopBarH + kRulesPanelH + 40) ? (cy - kTopBarH - kRulesPanelH - 2 * kPad) : 120;
    alarmList_.MoveWindow(kPad, kTopBarH, w, alarmH);

    const int rulesTitleY = kTopBarH + alarmH + 8;
    lblRulesTitle_.MoveWindow(kPad, rulesTitleY, w, 20);
    ruleList_.MoveWindow(kPad, rulesTitleY + 22, w, (cy > rulesTitleY + 28 + kPad) ? (cy - rulesTitleY - 22 - kPad) : 80);
}

BOOL CAlarmsView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CAlarmsView::OnCtlColor(CDC* pDC, CWnd* /*pWnd*/, UINT nCtlColor) {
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

void CAlarmsView::SetSelectedDevice(const std::string& deviceId) {
    if (deviceId.empty() || deviceId == rulesDeviceId_) {
        return;
    }
    rulesDeviceId_ = deviceId;
    RefreshRules();
}

void CAlarmsView::RefreshAlarms() {
    if (!::IsWindow(alarmList_.GetSafeHwnd())) {
        return;
    }
    const bool includeCleared = (chkShowCleared_.GetCheck() == BST_CHECKED);
    auto res = bootstrap_.Alarms().ListAlarms(includeCleared, 1000U);
    if (res.IsOk()) {
        alarms_ = res.Value();
    }
    alarmList_.SetItemCountEx(static_cast<int>(alarms_.size()), LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
    alarmList_.Invalidate(FALSE);

    if (rulesDeviceId_.empty()) {
        const auto snaps = bootstrap_.Devices().GetSnapshots();
        if (!snaps.empty()) {
            rulesDeviceId_ = snaps.front().config.deviceId;
            RefreshRules();
        }
    }
}

void CAlarmsView::RefreshRules() {
    if (!::IsWindow(ruleList_.GetSafeHwnd())) {
        return;
    }
    if (rulesDeviceId_.empty()) {
        return;
    }
    lblRulesTitle_.SetWindowTextW(ToCString("Configured Alarm Rules — " + rulesDeviceId_));
    auto res = bootstrap_.Alarms().ListRulesForDevice(rulesDeviceId_);
    if (res.IsError()) {
        return;
    }
    rules_ = res.Value();
    ruleList_.SetRedraw(FALSE);
    ruleList_.DeleteAllItems();
    for (int i = 0; i < static_cast<int>(rules_.size()); ++i) {
        const auto& r = rules_[static_cast<std::size_t>(i)];
        std::ostringstream idOss, thOss, hyOss;
        idOss << r.ruleId;
        thOss << std::fixed << std::setprecision(2) << r.thresholdVal;
        hyOss << std::fixed << std::setprecision(2) << r.hysteresisVal;
        ruleList_.InsertItem(i, ToCString(idOss.str()));
        ruleList_.SetItemText(i, 1, ToCString(r.metricKey));
        ruleList_.SetItemText(i, 2, ToCString(idms::domain::AlarmStrategyTypeToString(r.strategyType)));
        ruleList_.SetItemText(i, 3, ToCString(idms::domain::AlarmSeverityToString(r.severity)));
        ruleList_.SetItemText(i, 4, ToCString(thOss.str()));
        ruleList_.SetItemText(i, 5, ToCString(hyOss.str()));
        ruleList_.SetItemText(i, 6, r.enabled ? L"YES" : L"NO");
        ruleList_.SetItemText(i, 7, ToCString(r.messageTemplate));
    }
    ruleList_.SetRedraw(TRUE);
    ruleList_.Invalidate(FALSE);
}

void CAlarmsView::SyncPermissions() {
    const bool canAck = bootstrap_.Auth().HasPermission(Permissions::kAlarmAck);
    btnAckSelected_.EnableWindow(canAck);
    btnAckAll_.EnableWindow(canAck);
}

void CAlarmsView::OnGetAlarmDispInfo(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* info = reinterpret_cast<NMLVDISPINFOW*>(pNMHDR);
    const std::size_t row = static_cast<std::size_t>(info->item.iItem);
    if ((info->item.mask & LVIF_TEXT) && row < alarms_.size()) {
        const auto& a = alarms_[row];
        CString text;
        switch (info->item.iSubItem) {
            case 0: {
                std::ostringstream oss;
                oss << a.alarmId;
                text = ToCString(oss.str());
                break;
            }
            case 1: text = ToCString(idms::domain::AlarmSeverityToString(a.severity)); break;
            case 2: text = ToCString(idms::domain::AlarmStateToString(a.state)); break;
            case 3: text = ToCString(idms::core::FormatUtcIso8601(a.raisedAtMs)); break;
            case 4: text = ToCString(a.deviceId); break;
            case 5: text = ToCString(a.metricKey); break;
            case 6: {
                std::ostringstream oss;
                oss << std::fixed << std::setprecision(2) << a.triggeredValue;
                text = ToCString(oss.str());
                break;
            }
            case 7: text = ToCString(a.message); break;
            case 8: text = ToCString(a.ackNote); break;
            default: break;
        }
        wcsncpy_s(info->item.pszText, static_cast<std::size_t>(info->item.cchTextMax),
                  text.GetString(), _TRUNCATE);
    }
    *pResult = 0;
}

void CAlarmsView::OnAlarmCustomDraw(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* cd = reinterpret_cast<LPNMLVCUSTOMDRAW>(pNMHDR);
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        const std::size_t row = static_cast<std::size_t>(cd->nmcd.dwItemSpec);
        cd->clrTextBk = (row % 2U == 0U) ? ThemeColors::kBgPanel : ThemeColors::kBgSurface;
        cd->clrText = ThemeColors::kTextPrimary;
        if (row < alarms_.size()) {
            cd->clrText = ColorForAlarmSeverity(alarms_[row].severity);
            if (alarms_[row].state == idms::domain::AlarmState::Cleared) {
                cd->clrText = ThemeColors::kTextMuted;
            }
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    *pResult = CDRF_DODEFAULT;
}

void CAlarmsView::OnAlarmSelChanged(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* nm = reinterpret_cast<LPNMLISTVIEW>(pNMHDR);
    if ((nm->uChanged & LVIF_STATE) && (nm->uNewState & LVIS_SELECTED)) {
        const std::size_t row = static_cast<std::size_t>(nm->iItem);
        if (row < alarms_.size() && alarms_[row].deviceId != rulesDeviceId_) {
            rulesDeviceId_ = alarms_[row].deviceId;
            RefreshRules();
        }
    }
    *pResult = 0;
}

void CAlarmsView::OnAckSelected() {
    const int sel = alarmList_.GetNextItem(-1, LVNI_SELECTED);
    if (sel < 0 || static_cast<std::size_t>(sel) >= alarms_.size()) {
        return;
    }
    CString note;
    editAckNote_.GetWindowTextW(note);
    auto res = bootstrap_.Alarms().AcknowledgeAlarm(
        bootstrap_.Auth(), alarms_[static_cast<std::size_t>(sel)].alarmId, ToUtf8(note));
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Acknowledge Alarm", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshAlarms();
}

void CAlarmsView::OnAckAll() {
    CString note;
    editAckNote_.GetWindowTextW(note);
    auto res = bootstrap_.Alarms().AcknowledgeAllActive(bootstrap_.Auth(), ToUtf8(note));
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Acknowledge All", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshAlarms();
}

void CAlarmsView::OnFilterChanged() {
    RefreshAlarms();
}

}  // namespace ui
}  // namespace idms
