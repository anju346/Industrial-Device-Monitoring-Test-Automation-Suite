#include "idms/ui/AlarmStripPane.h"

#include <iomanip>
#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/ui/Resource.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

BEGIN_MESSAGE_MAP(CAlarmStripPane, CDockablePane)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_PAINT()
    ON_NOTIFY(LVN_GETDISPINFOW, ID_CTRL_ALARM_LIST, &CAlarmStripPane::OnGetDispInfo)
    ON_NOTIFY(NM_CUSTOMDRAW, ID_CTRL_ALARM_LIST, &CAlarmStripPane::OnListCustomDraw)
END_MESSAGE_MAP()

CAlarmStripPane::CAlarmStripPane() {}

int CAlarmStripPane::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CDockablePane::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    fonts_.EnsureCreated(this);
    const DWORD style = WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_OWNERDATA |
                        LVS_SINGLESEL | LVS_SHOWSELALWAYS;
    list_.Create(style, CRect(0, 0, 0, 0), this, ID_CTRL_ALARM_LIST);
    list_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    list_.SetFont(&fonts_.Body());
    list_.SetBkColor(ThemeColors::kBgPanel);
    list_.SetTextBkColor(ThemeColors::kBgPanel);
    list_.SetTextColor(ThemeColors::kTextPrimary);

    list_.InsertColumn(0, L"Severity", LVCFMT_LEFT, 90);
    list_.InsertColumn(1, L"Raised UTC", LVCFMT_LEFT, 165);
    list_.InsertColumn(2, L"Device", LVCFMT_LEFT, 115);
    list_.InsertColumn(3, L"Metric", LVCFMT_LEFT, 120);
    list_.InsertColumn(4, L"Value", LVCFMT_RIGHT, 85);
    list_.InsertColumn(5, L"State", LVCFMT_LEFT, 110);
    list_.InsertColumn(6, L"Message", LVCFMT_LEFT, 360);
    return 0;
}

void CAlarmStripPane::OnSize(UINT nType, int cx, int cy) {
    CDockablePane::OnSize(nType, cx, cy);
    if (::IsWindow(list_.GetSafeHwnd())) {
        list_.SetWindowPos(nullptr, 1, 1, cx - 2, cy - 2,
                           SWP_NOACTIVATE | SWP_NOZORDER);
    }
}

void CAlarmStripPane::OnPaint() {
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    dc.Draw3dRect(rc, ThemeColors::kBorder, ThemeColors::kBorder);
}

void CAlarmStripPane::RefreshAlarms(const std::vector<idms::domain::Alarm>& alarms) {
    alarms_ = alarms;
    if (::IsWindow(list_.GetSafeHwnd())) {
        list_.SetItemCountEx(static_cast<int>(alarms_.size()),
                             LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
        list_.Invalidate(FALSE);
    }
}

void CAlarmStripPane::OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult) {
    NMLVDISPINFOW* info = reinterpret_cast<NMLVDISPINFOW*>(pNMHDR);
    *pResult = 0;

    if ((info->item.mask & LVIF_TEXT) == 0) {
        return;
    }
    const std::size_t row = static_cast<std::size_t>(info->item.iItem);
    if (row >= alarms_.size()) {
        return;
    }
    const idms::domain::Alarm& a = alarms_[row];
    CString text;
    switch (info->item.iSubItem) {
        case 0: text = ToCString(idms::domain::AlarmSeverityToString(a.severity)); break;
        case 1: text = ToCString(idms::core::FormatUtcIso8601(a.raisedAtMs)); break;
        case 2: text = ToCString(a.deviceId); break;
        case 3: text = ToCString(a.metricKey); break;
        case 4: {
            std::ostringstream oss;
            oss << std::fixed << std::setprecision(2) << a.triggeredValue;
            text = ToCString(oss.str());
            break;
        }
        case 5: text = ToCString(idms::domain::AlarmStateToString(a.state)); break;
        case 6: text = ToCString(a.message); break;
        default: break;
    }
    wcsncpy_s(info->item.pszText, static_cast<std::size_t>(info->item.cchTextMax),
              text.GetString(), _TRUNCATE);
}

void CAlarmStripPane::OnListCustomDraw(NMHDR* pNMHDR, LRESULT* pResult) {
    NMLVCUSTOMDRAW* cd = reinterpret_cast<NMLVCUSTOMDRAW*>(pNMHDR);
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        const std::size_t row = static_cast<std::size_t>(cd->nmcd.dwItemSpec);
        if (row < alarms_.size()) {
            cd->clrText = ColorForAlarmSeverity(alarms_[row].severity);
            cd->clrTextBk = ThemeColors::kBgPanel;
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    *pResult = CDRF_DODEFAULT;
}

}  // namespace ui
}  // namespace idms
