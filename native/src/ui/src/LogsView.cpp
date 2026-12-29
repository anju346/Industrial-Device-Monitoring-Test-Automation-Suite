#include "idms/ui/LogsView.h"

#include <algorithm>
#include <cctype>
#include <cwchar>
#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

using idms::core::LogLevel;

namespace {
static const UINT kIdComboLevel = 46001;
static const UINT kIdEditSearch = 46002;
static const UINT kIdChkFollow  = 46003;
static const UINT kIdBtnRefresh = 46004;
static const UINT kIdLogList    = 46005;
static const int kTopBarH       = 40;
static const int kPad           = 10;

std::string ToLowerAscii(const std::string& input) {
    std::string out(input);
    for (std::size_t i = 0U; i < out.size(); ++i) {
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    }
    return out;
}

COLORREF ColorForLogLevel(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Critical:
        case LogLevel::Error:   return ThemeColors::kStatusRed;
        case LogLevel::Warning: return ThemeColors::kStatusAmber;
        case LogLevel::Info:    return ThemeColors::kStatusCyan;
        default:                return ThemeColors::kTextMuted;
    }
}
}  // namespace

BEGIN_MESSAGE_MAP(CLogsView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_NOTIFY(LVN_GETDISPINFO, kIdLogList, &CLogsView::OnGetDispInfo)
    ON_NOTIFY(NM_CUSTOMDRAW, kIdLogList, &CLogsView::OnListCustomDraw)
    ON_CBN_SELCHANGE(kIdComboLevel, &CLogsView::OnFilterChanged)
    ON_EN_CHANGE(kIdEditSearch, &CLogsView::OnFilterChanged)
    ON_BN_CLICKED(kIdBtnRefresh, &CLogsView::OnFilterChanged)
END_MESSAGE_MAP()

CLogsView::CLogsView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgInputBrush_.CreateSolidBrush(ThemeColors::kBgInput);
}

BOOL CLogsView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"Logs", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CLogsView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    lblLevel_.Create(L"Min Level:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 68, 20), this);
    comboLevel_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 96, 180), this, kIdComboLevel);
    comboLevel_.AddString(L"TRACE");
    comboLevel_.AddString(L"DEBUG");
    comboLevel_.AddString(L"INFO");
    comboLevel_.AddString(L"WARN");
    comboLevel_.AddString(L"ERROR");
    comboLevel_.AddString(L"CRITICAL");
    comboLevel_.SetCurSel(2);  // INFO

    lblSearch_.Create(L"Filter:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 44, 20), this);
    editSearch_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 220, 23), this, kIdEditSearch);
    chkAutoFollow_.Create(L"Auto-Follow", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(0, 0, 98, 22), this, kIdChkFollow);
    chkAutoFollow_.SetCheck(BST_CHECKED);
    btnRefresh_.Create(L"Refresh", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 76, 26), this, kIdBtnRefresh);
    lblCount_.Create(L"0 records", WS_CHILD | WS_VISIBLE | SS_RIGHT, CRect(0, 0, 120, 20), this);

    lblLevel_.SetFont(&fonts_.SemiBold());
    comboLevel_.SetFont(&fonts_.Body());
    lblSearch_.SetFont(&fonts_.SemiBold());
    editSearch_.SetFont(&fonts_.Body());
    chkAutoFollow_.SetFont(&fonts_.Body());
    btnRefresh_.SetFont(&fonts_.SemiBold());
    lblCount_.SetFont(&fonts_.Body());

    list_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL,
        CRect(kPad, kTopBarH, 880, 560),
        this,
        kIdLogList);
    list_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    list_.SetBkColor(ThemeColors::kBgInput);
    list_.SetTextBkColor(ThemeColors::kBgInput);
    list_.SetTextColor(ThemeColors::kTextPrimary);
    list_.SetFont(&fonts_.Mono());

    list_.InsertColumn(0, L"Seq", LVCFMT_RIGHT, 62);
    list_.InsertColumn(1, L"Timestamp (UTC)", LVCFMT_LEFT, 165);
    list_.InsertColumn(2, L"Level", LVCFMT_LEFT, 76);
    list_.InsertColumn(3, L"Component", LVCFMT_LEFT, 135);
    list_.InsertColumn(4, L"Correlation ID", LVCFMT_LEFT, 140);
    list_.InsertColumn(5, L"Message", LVCFMT_LEFT, 420);

    RefreshLogs();
    return 0;
}

void CLogsView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(list_.GetSafeHwnd())) {
        return;
    }

    int x = kPad;
    const int y = 10;
    lblLevel_.MoveWindow(x, y + 3, 66, 20); x += 68;
    comboLevel_.MoveWindow(x, y, 96, 180); x += 108;
    lblSearch_.MoveWindow(x, y + 3, 42, 20); x += 44;
    editSearch_.MoveWindow(x, y + 1, 220, 23); x += 232;
    chkAutoFollow_.MoveWindow(x, y + 2, 96, 22); x += 102;
    btnRefresh_.MoveWindow(x, y - 1, 76, 26);

    if (cx > x + 100) {
        lblCount_.MoveWindow(cx - kPad - 130, y + 3, 130, 20);
    }

    list_.MoveWindow(
        kPad,
        kTopBarH,
        (cx > 2 * kPad) ? (cx - 2 * kPad) : 100,
        (cy > kTopBarH + kPad) ? (cy - kTopBarH - kPad) : 100);
}

BOOL CLogsView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CLogsView::OnCtlColor(CDC* pDC, CWnd* /*pWnd*/, UINT nCtlColor) {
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

void CLogsView::RefreshLogs() {
    if (!::IsWindow(list_.GetSafeHwnd())) {
        return;
    }
    const int minLvlIdx = comboLevel_.GetCurSel();
    const int minLvl = (minLvlIdx >= 0) ? minLvlIdx : static_cast<int>(LogLevel::Info);

    CString searchW;
    editSearch_.GetWindowTextW(searchW);
    const std::string needle = ToLowerAscii(ToUtf8(searchW));

    const auto records = bootstrap_.Logger().GetRecentRecords(2000U);
    filtered_.clear();
    filtered_.reserve(records.size());
    for (std::size_t i = 0U; i < records.size(); ++i) {
        if (static_cast<int>(records[i].level) < minLvl) {
            continue;
        }
        if (!needle.empty()) {
            const std::string compLow = ToLowerAscii(records[i].component);
            const std::string msgLow = ToLowerAscii(records[i].message);
            const std::string cidLow = ToLowerAscii(records[i].correlationId);
            if (compLow.find(needle) == std::string::npos &&
                msgLow.find(needle) == std::string::npos &&
                cidLow.find(needle) == std::string::npos) {
                continue;
            }
        }
        filtered_.push_back(records[i]);
    }

    list_.SetItemCountEx(static_cast<int>(filtered_.size()), LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
    if (chkAutoFollow_.GetCheck() == BST_CHECKED && !filtered_.empty()) {
        list_.EnsureVisible(static_cast<int>(filtered_.size()) - 1, FALSE);
    }
    list_.Invalidate(FALSE);

    std::ostringstream oss;
    oss << filtered_.size() << " records";
    lblCount_.SetWindowTextW(ToCString(oss.str()));
}

void CLogsView::OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* info = reinterpret_cast<NMLVDISPINFOW*>(pNMHDR);
    const std::size_t row = static_cast<std::size_t>(info->item.iItem);
    if ((info->item.mask & LVIF_TEXT) && row < filtered_.size()) {
        const auto& r = filtered_[row];
        CString text;
        switch (info->item.iSubItem) {
            case 0: {
                std::ostringstream oss;
                oss << r.sequence;
                text = ToCString(oss.str());
                break;
            }
            case 1: text = ToCString(idms::core::FormatUtcIso8601(r.timestampMs)); break;
            case 2: text = ToCString(idms::core::LogLevelToString(r.level)); break;
            case 3: text = ToCString(r.component); break;
            case 4: text = ToCString(r.correlationId); break;
            case 5: text = ToCString(r.message); break;
            default: break;
        }
        wcsncpy_s(info->item.pszText, static_cast<std::size_t>(info->item.cchTextMax),
                  text.GetString(), _TRUNCATE);
    }
    *pResult = 0;
}

void CLogsView::OnListCustomDraw(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* cd = reinterpret_cast<LPNMLVCUSTOMDRAW>(pNMHDR);
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        const std::size_t row = static_cast<std::size_t>(cd->nmcd.dwItemSpec);
        cd->clrTextBk = (row % 2U == 0U) ? ThemeColors::kBgInput : ThemeColors::kBgPanel;
        cd->clrText = ThemeColors::kTextPrimary;
        if (row < filtered_.size()) {
            cd->clrText = ColorForLogLevel(filtered_[row].level);
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    *pResult = CDRF_DODEFAULT;
}

void CLogsView::OnFilterChanged() {
    RefreshLogs();
}

}  // namespace ui
}  // namespace idms
