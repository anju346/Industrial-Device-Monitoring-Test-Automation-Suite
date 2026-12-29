#include "idms/ui/ReportsView.h"

#include <afxdlgs.h>

#include <cwchar>
#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

namespace Permissions = idms::domain::Permissions;
using idms::domain::ReportFormat;

namespace {
static const UINT kIdComboType   = 48001;
static const UINT kIdComboDevice = 48002;
static const UINT kIdComboMetric = 48003;
static const UINT kIdComboRange  = 48004;
static const UINT kIdBtnGen      = 48005;
static const UINT kIdBtnCsv      = 48006;
static const UINT kIdBtnHtml     = 48007;
static const UINT kIdBtnJson     = 48008;
static const UINT kIdPreviewList = 48009;
static const int kPad            = 10;
static const int kTopH           = 76;
}  // namespace

BEGIN_MESSAGE_MAP(CReportsView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_CBN_SELCHANGE(kIdComboType, &CReportsView::OnTypeChanged)
    ON_CBN_SELCHANGE(kIdComboDevice, &CReportsView::OnDeviceChanged)
    ON_BN_CLICKED(kIdBtnGen, &CReportsView::OnGeneratePreview)
    ON_BN_CLICKED(kIdBtnCsv, &CReportsView::OnExportCsv)
    ON_BN_CLICKED(kIdBtnHtml, &CReportsView::OnExportHtml)
    ON_BN_CLICKED(kIdBtnJson, &CReportsView::OnExportJson)
    ON_NOTIFY(LVN_GETDISPINFO, kIdPreviewList, &CReportsView::OnGetDispInfo)
END_MESSAGE_MAP()

CReportsView::CReportsView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
}

BOOL CReportsView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"Reports", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CReportsView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    lblType_.Create(L"Report:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 52, 20), this);
    comboType_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 175, 160), this, kIdComboType);
    comboType_.AddString(L"Alarm Summary");
    comboType_.AddString(L"Telemetry History");
    comboType_.AddString(L"Test Execution Runs");
    comboType_.SetCurSel(0);

    lblDevice_.Create(L"Device:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 50, 20), this);
    comboDevice_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 165, 200), this, kIdComboDevice);

    lblMetric_.Create(L"Metric:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 48, 20), this);
    comboMetric_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 155, 200), this, kIdComboMetric);

    lblRange_.Create(L"Range:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 48, 20), this);
    comboRange_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 110, 160), this, kIdComboRange);
    comboRange_.AddString(L"Last 1 Hour");
    comboRange_.AddString(L"Last 24 Hours");
    comboRange_.AddString(L"Last 7 Days");
    comboRange_.SetCurSel(1);

    btnGenerate_.Create(L"Generate Preview", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 128, 26), this, kIdBtnGen);
    btnCsv_.Create(L"Export CSV...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 102, 26), this, kIdBtnCsv);
    btnHtml_.Create(L"Export HTML...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 110, 26), this, kIdBtnHtml);
    btnJson_.Create(L"Export JSON...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 108, 26), this, kIdBtnJson);

    lblSummary_.Create(L"Select a report type and click Generate Preview.",
                       WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, CRect(0, 0, 500, 22), this);

    previewList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL,
        CRect(kPad, kTopH + 26, 880, 560),
        this,
        kIdPreviewList);
    previewList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    previewList_.SetBkColor(ThemeColors::kBgPanel);
    previewList_.SetTextBkColor(ThemeColors::kBgPanel);
    previewList_.SetTextColor(ThemeColors::kTextPrimary);

    lblType_.SetFont(&fonts_.SemiBold());
    lblDevice_.SetFont(&fonts_.SemiBold());
    lblMetric_.SetFont(&fonts_.SemiBold());
    lblRange_.SetFont(&fonts_.SemiBold());
    comboType_.SetFont(&fonts_.Body());
    comboDevice_.SetFont(&fonts_.Body());
    comboMetric_.SetFont(&fonts_.Body());
    comboRange_.SetFont(&fonts_.Body());
    btnGenerate_.SetFont(&fonts_.SemiBold());
    btnCsv_.SetFont(&fonts_.SemiBold());
    btnHtml_.SetFont(&fonts_.SemiBold());
    btnJson_.SetFont(&fonts_.SemiBold());
    lblSummary_.SetFont(&fonts_.Body());
    previewList_.SetFont(&fonts_.Body());

    RefreshDevicesList();
    OnTypeChanged();
    SyncPermissions();
    return 0;
}

void CReportsView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(previewList_.GetSafeHwnd())) {
        return;
    }

    int x = kPad;
    const int y1 = 10;
    lblType_.MoveWindow(x, y1 + 3, 50, 20); x += 52;
    comboType_.MoveWindow(x, y1, 170, 160); x += 182;
    lblDevice_.MoveWindow(x, y1 + 3, 48, 20); x += 50;
    comboDevice_.MoveWindow(x, y1, 160, 200); x += 172;
    lblMetric_.MoveWindow(x, y1 + 3, 46, 20); x += 48;
    comboMetric_.MoveWindow(x, y1, 150, 200); x += 162;
    lblRange_.MoveWindow(x, y1 + 3, 46, 20); x += 48;
    comboRange_.MoveWindow(x, y1, 110, 160);

    const int y2 = 42;
    int x2 = kPad;
    btnGenerate_.MoveWindow(x2, y2, 128, 26); x2 += 140;
    btnCsv_.MoveWindow(x2, y2, 102, 26); x2 += 108;
    btnHtml_.MoveWindow(x2, y2, 110, 26); x2 += 116;
    btnJson_.MoveWindow(x2, y2, 108, 26); x2 += 122;

    const int availW = (cx > 2 * kPad) ? (cx - 2 * kPad) : 100;
    lblSummary_.MoveWindow(x2, y2 + 2, (cx > x2 + kPad) ? (cx - x2 - kPad) : 80, 22);
    previewList_.MoveWindow(kPad, kTopH, availW, (cy > kTopH + kPad) ? (cy - kTopH - kPad) : 120);
}

BOOL CReportsView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CReportsView::OnCtlColor(CDC* pDC, CWnd* /*pWnd*/, UINT nCtlColor) {
    if (nCtlColor == CTLCOLOR_STATIC) {
        pDC->SetBkColor(ThemeColors::kBgWindow);
        pDC->SetTextColor(ThemeColors::kTextPrimary);
        return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
    }
    return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
}

void CReportsView::RefreshDevicesList() {
    if (!::IsWindow(comboDevice_.GetSafeHwnd())) {
        return;
    }
    deviceIds_.clear();
    comboDevice_.ResetContent();
    const auto snaps = bootstrap_.Devices().GetSnapshots();
    for (std::size_t i = 0U; i < snaps.size(); ++i) {
        deviceIds_.push_back(snaps[i].config.deviceId);
        comboDevice_.AddString(ToCString(snaps[i].config.deviceId));
    }
    if (!deviceIds_.empty()) {
        comboDevice_.SetCurSel(0);
        PopulateMetricsForDevice();
    }
}

void CReportsView::PopulateMetricsForDevice() {
    metricKeys_.clear();
    comboMetric_.ResetContent();
    const int sel = comboDevice_.GetCurSel();
    if (sel < 0 || static_cast<std::size_t>(sel) >= deviceIds_.size()) {
        return;
    }
    auto snapRes = bootstrap_.Devices().GetSnapshot(deviceIds_[static_cast<std::size_t>(sel)]);
    if (snapRes.IsError()) {
        return;
    }
    const auto& metrics = snapRes.Value().config.metrics;
    for (std::size_t i = 0U; i < metrics.size(); ++i) {
        metricKeys_.push_back(metrics[i].metricKey);
        comboMetric_.AddString(ToCString(metrics[i].metricKey));
    }
    if (!metricKeys_.empty()) {
        comboMetric_.SetCurSel(0);
    }
}

void CReportsView::SyncPermissions() {
    const bool canExport = bootstrap_.Auth().HasPermission(Permissions::kReportExport);
    btnCsv_.EnableWindow(canExport);
    btnHtml_.EnableWindow(canExport);
    btnJson_.EnableWindow(canExport);
}

void CReportsView::OnTypeChanged() {
    const int idx = comboType_.GetCurSel();
    comboDevice_.EnableWindow(idx == 1 || idx == 2);
    comboMetric_.EnableWindow(idx == 1);
    comboRange_.EnableWindow(idx == 0 || idx == 1);
}

void CReportsView::OnDeviceChanged() {
    PopulateMetricsForDevice();
}

void CReportsView::RebuildColumns() {
    CHeaderCtrl* hdr = previewList_.GetHeaderCtrl();
    const int count = (hdr != nullptr) ? hdr->GetItemCount() : 0;
    for (int i = count - 1; i >= 0; --i) {
        previewList_.DeleteColumn(i);
    }
    for (int i = 0; i < static_cast<int>(currentData_.columns.size()); ++i) {
        previewList_.InsertColumn(i, ToCString(currentData_.columns[static_cast<std::size_t>(i)]), LVCFMT_LEFT, 145);
    }
}

void CReportsView::OnGeneratePreview() {
    const std::int64_t nowMs = idms::core::NowEpochMs();
    static const std::int64_t kDurationsMs[] = {
        60LL * 60LL * 1000LL,
        24LL * 60LL * 60LL * 1000LL,
        7LL * 24LL * 60LL * 60LL * 1000LL
    };
    const int rSel = comboRange_.GetCurSel();
    const std::int64_t spanMs = (rSel >= 0 && rSel < 3) ? kDurationsMs[rSel] : kDurationsMs[1];

    const int typeIdx = comboType_.GetCurSel();
    const int dSel = comboDevice_.GetCurSel();
    const int mSel = comboMetric_.GetCurSel();
    const std::string devId = (dSel >= 0 && static_cast<std::size_t>(dSel) < deviceIds_.size())
        ? deviceIds_[static_cast<std::size_t>(dSel)] : std::string();
    const std::string metricKey = (mSel >= 0 && static_cast<std::size_t>(mSel) < metricKeys_.size())
        ? metricKeys_[static_cast<std::size_t>(mSel)] : std::string();

    idms::core::Result<idms::domain::ReportDataSet> res =
        idms::core::Result<idms::domain::ReportDataSet>::Err(idms::core::ErrorCode::InvalidArgument, "Unknown report type");

    if (typeIdx == 0) {
        res = bootstrap_.Reporting().BuildAlarmSummaryReport(nowMs - spanMs, nowMs, true, 500U);
    } else if (typeIdx == 1) {
        res = bootstrap_.Reporting().BuildTelemetryReport(devId, metricKey, nowMs - spanMs, nowMs, 500U);
    } else if (typeIdx == 2) {
        res = bootstrap_.Reporting().BuildTestRunReport(devId, 100U);
    }

    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Report Preview", MB_ICONWARNING | MB_OK);
        return;
    }

    currentData_ = res.Value();
    RebuildColumns();
    previewList_.SetItemCountEx(static_cast<int>(currentData_.rows.size()), LVSICF_NOINVALIDATEALL | LVSICF_NOSCROLL);
    previewList_.Invalidate(FALSE);

    std::ostringstream oss;
    oss << currentData_.title << "  |  " << currentData_.rows.size() << " rows  |  " << currentData_.generatedAtUtc;
    lblSummary_.SetWindowTextW(ToCString(oss.str()));
}

void CReportsView::ExportCurrent(ReportFormat format, const wchar_t* ext, const wchar_t* filter) {
    if (currentData_.columns.empty()) {
        OnGeneratePreview();
        if (currentData_.columns.empty()) {
            return;
        }
    }
    CString defaultName;
    defaultName.Format(L"idms_report.%s", ext);
    CFileDialog dlg(FALSE, ext, defaultName, OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY, filter, this);
    if (dlg.DoModal() != IDOK) {
        return;
    }

    auto res = bootstrap_.Reporting().ExportToFile(
        bootstrap_.Auth(), currentData_, format, ToUtf8(dlg.GetPathName()));
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Export Report", MB_ICONERROR | MB_OK);
        return;
    }
    MessageBoxW(L"Report exported successfully.", L"Export Complete", MB_ICONINFORMATION | MB_OK);
}

void CReportsView::OnExportCsv() {
    ExportCurrent(ReportFormat::Csv, L"csv", L"CSV Files (*.csv)|*.csv|All Files (*.*)|*.*||");
}

void CReportsView::OnExportHtml() {
    ExportCurrent(ReportFormat::Html, L"html", L"HTML Files (*.html)|*.html|All Files (*.*)|*.*||");
}

void CReportsView::OnExportJson() {
    ExportCurrent(ReportFormat::Json, L"json", L"JSON Files (*.json)|*.json|All Files (*.*)|*.*||");
}

void CReportsView::OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* info = reinterpret_cast<NMLVDISPINFOW*>(pNMHDR);
    const std::size_t row = static_cast<std::size_t>(info->item.iItem);
    const std::size_t col = static_cast<std::size_t>(info->item.iSubItem);
    if ((info->item.mask & LVIF_TEXT) &&
        row < currentData_.rows.size() &&
        col < currentData_.rows[row].size()) {
        const CString text = ToCString(currentData_.rows[row][col]);
        wcsncpy_s(info->item.pszText, static_cast<std::size_t>(info->item.cchTextMax),
                  text.GetString(), _TRUNCATE);
    }
    *pResult = 0;
}

}  // namespace ui
}  // namespace idms
