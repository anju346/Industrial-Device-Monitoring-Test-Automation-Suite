#include "idms/ui/MonitorView.h"

#include <algorithm>
#include <iomanip>
#include <sstream>

#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

namespace {
static const UINT kIdComboDev    = 44001;
static const UINT kIdComboMetric = 44002;
static const UINT kIdComboWin    = 44003;
static const UINT kIdChkFreeze   = 44004;
static const UINT kIdBtnReset    = 44005;
static const UINT kIdChart       = 44006;
static const int kTopBarH        = 40;
static const int kStatsBarH      = 28;
static const int kPad            = 10;
}  // namespace

BEGIN_MESSAGE_MAP(CMonitorView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_CBN_SELCHANGE(kIdComboDev, &CMonitorView::OnDeviceSelChanged)
    ON_CBN_SELCHANGE(kIdComboMetric, &CMonitorView::OnMetricSelChanged)
    ON_CBN_SELCHANGE(kIdComboWin, &CMonitorView::OnWindowSelChanged)
    ON_BN_CLICKED(kIdBtnReset, &CMonitorView::OnResetZoom)
END_MESSAGE_MAP()

CMonitorView::CMonitorView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgPanelBrush_.CreateSolidBrush(ThemeColors::kBgPanel);
}

BOOL CMonitorView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"Monitor", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CMonitorView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    lblDevice_.Create(L"Device:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 54, 20), this);
    comboDevice_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 175, 200), this, kIdComboDev);
    lblMetric_.Create(L"Metric:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 50, 20), this);
    comboMetric_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 165, 200), this, kIdComboMetric);
    lblWindow_.Create(L"Samples:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 60, 20), this);
    comboWindow_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 80, 160), this, kIdComboWin);
    comboWindow_.AddString(L"60");
    comboWindow_.AddString(L"150");
    comboWindow_.AddString(L"300");
    comboWindow_.AddString(L"600");
    comboWindow_.SetCurSel(1);

    chkFreeze_.Create(L"Freeze", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, CRect(0, 0, 72, 22), this, kIdChkFreeze);
    btnResetZoom_.Create(L"Reset Zoom", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 96, 26), this, kIdBtnReset);

    lblStats_.Create(L"Latest: --  |  Min: --  |  Max: --  |  Avg: --  |  Samples: 0",
                     WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, CRect(0, 0, 600, kStatsBarH), this);
    chart_.CreateChart(this, CRect(kPad, kTopBarH + kPad, 800, 500), kIdChart);

    lblDevice_.SetFont(&fonts_.SemiBold());
    lblMetric_.SetFont(&fonts_.SemiBold());
    lblWindow_.SetFont(&fonts_.SemiBold());
    comboDevice_.SetFont(&fonts_.Body());
    comboMetric_.SetFont(&fonts_.Body());
    comboWindow_.SetFont(&fonts_.Body());
    chkFreeze_.SetFont(&fonts_.Body());
    btnResetZoom_.SetFont(&fonts_.SemiBold());
    lblStats_.SetFont(&fonts_.Mono());

    RefreshDevicesList();
    RefreshChart();
    return 0;
}

void CMonitorView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(chart_.GetSafeHwnd())) {
        return;
    }

    int x = kPad;
    const int y = 10;
    lblDevice_.MoveWindow(x, y + 3, 52, 20); x += 54;
    comboDevice_.MoveWindow(x, y, 175, 200); x += 187;
    lblMetric_.MoveWindow(x, y + 3, 48, 20); x += 50;
    comboMetric_.MoveWindow(x, y, 165, 200); x += 177;
    lblWindow_.MoveWindow(x, y + 3, 58, 20); x += 60;
    comboWindow_.MoveWindow(x, y, 76, 160); x += 88;
    chkFreeze_.MoveWindow(x, y + 1, 70, 22); x += 78;
    btnResetZoom_.MoveWindow(x, y - 1, 96, 26);

    const int chartTop = kTopBarH + 4;
    const int chartH = (cy > chartTop + kStatsBarH + kPad) ? (cy - chartTop - kStatsBarH - kPad) : 120;
    chart_.MoveWindow(kPad, chartTop, (cx > 2 * kPad) ? (cx - 2 * kPad) : 100, chartH);
    lblStats_.MoveWindow(kPad, chartTop + chartH + 4, (cx > 2 * kPad) ? (cx - 2 * kPad) : 100, kStatsBarH - 4);
}

BOOL CMonitorView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CMonitorView::OnCtlColor(CDC* pDC, CWnd* /*pWnd*/, UINT nCtlColor) {
    if (nCtlColor == CTLCOLOR_STATIC) {
        pDC->SetBkColor(ThemeColors::kBgWindow);
        pDC->SetTextColor(ThemeColors::kTextPrimary);
        return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
    }
    return static_cast<HBRUSH>(bgWindowBrush_.GetSafeHandle());
}

void CMonitorView::RefreshDevicesList() {
    if (!::IsWindow(comboDevice_.GetSafeHwnd())) {
        return;
    }
    std::string prevId;
    const int prevSel = comboDevice_.GetCurSel();
    if (prevSel >= 0 && static_cast<std::size_t>(prevSel) < deviceIds_.size()) {
        prevId = deviceIds_[static_cast<std::size_t>(prevSel)];
    }

    const auto snaps = bootstrap_.Devices().GetSnapshots();
    deviceIds_.clear();
    comboDevice_.ResetContent();
    int restore = 0;
    for (std::size_t i = 0U; i < snaps.size(); ++i) {
        deviceIds_.push_back(snaps[i].config.deviceId);
        comboDevice_.AddString(ToCString(snaps[i].config.deviceId + " — " + snaps[i].config.name));
        if (snaps[i].config.deviceId == prevId) {
            restore = static_cast<int>(i);
        }
    }
    if (!deviceIds_.empty()) {
        comboDevice_.SetCurSel(restore);
        PopulateMetricsForSelectedDevice();
    }
}

void CMonitorView::PopulateMetricsForSelectedDevice() {
    metricKeys_.clear();
    metricUnits_.clear();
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
        metricUnits_.push_back(metrics[i].unit);
        comboMetric_.AddString(ToCString(metrics[i].displayName + " (" + metrics[i].unit + ")"));
    }
    if (!metricKeys_.empty()) {
        comboMetric_.SetCurSel(0);
    }
}

void CMonitorView::SelectDeviceById(const std::string& deviceId) {
    for (std::size_t i = 0U; i < deviceIds_.size(); ++i) {
        if (deviceIds_[i] == deviceId) {
            comboDevice_.SetCurSel(static_cast<int>(i));
            PopulateMetricsForSelectedDevice();
            RefreshChart();
            break;
        }
    }
}

void CMonitorView::RefreshChart() {
    if (!::IsWindow(chart_.GetSafeHwnd()) || chkFreeze_.GetCheck() == BST_CHECKED) {
        return;
    }
    const int dSel = comboDevice_.GetCurSel();
    const int mSel = comboMetric_.GetCurSel();
    if (dSel < 0 || mSel < 0 ||
        static_cast<std::size_t>(dSel) >= deviceIds_.size() ||
        static_cast<std::size_t>(mSel) >= metricKeys_.size()) {
        return;
    }

    static const std::size_t kWinSizes[] = { 60U, 150U, 300U, 600U };
    const int wSel = comboWindow_.GetCurSel();
    const std::size_t maxCount = (wSel >= 0 && wSel < 4) ? kWinSizes[wSel] : 150U;

    const std::string& devId = deviceIds_[static_cast<std::size_t>(dSel)];
    const std::string& metricKey = metricKeys_[static_cast<std::size_t>(mSel)];
    const std::string& unit = metricUnits_[static_cast<std::size_t>(mSel)];

    ChartSeries primary;
    primary.label = metricKey;
    primary.unit = unit;
    primary.color = ThemeColors::kStatusCyan;
    primary.samples = bootstrap_.Monitoring().GetLatestSamples(devId, metricKey, maxCount);

    // Pull threshold lines from enabled Alarm Rules
    bool hasWarn = false;
    double warnVal = 0.0;
    bool hasCrit = false;
    double critVal = 0.0;
    auto rulesRes = bootstrap_.Alarms().ListRulesForDevice(devId);
    if (rulesRes.IsOk()) {
        const auto& rules = rulesRes.Value();
        for (std::size_t i = 0U; i < rules.size(); ++i) {
            if (rules[i].enabled && rules[i].metricKey == metricKey) {
                if (rules[i].severity == idms::domain::AlarmSeverity::Warning && !hasWarn) {
                    hasWarn = true;
                    warnVal = rules[i].thresholdVal;
                } else if (rules[i].severity == idms::domain::AlarmSeverity::Critical && !hasCrit) {
                    hasCrit = true;
                    critVal = rules[i].thresholdVal;
                }
            }
        }
    }

    chart_.SetTitle(devId + " — " + metricKey + (unit.empty() ? "" : (" [" + unit + "]")));
    chart_.SetThresholds(hasWarn, warnVal, hasCrit, critVal);
    std::vector<ChartSeries> series;
    series.push_back(primary);
    chart_.SetSeries(series);

    if (primary.samples.empty()) {
        lblStats_.SetWindowTextW(L"Latest: --  |  Min: --  |  Max: --  |  Avg: --  |  Samples: 0");
    } else {
        double minV = primary.samples[0].value;
        double maxV = primary.samples[0].value;
        double sum = 0.0;
        for (std::size_t i = 0U; i < primary.samples.size(); ++i) {
            minV = (std::min)(minV, primary.samples[i].value);
            maxV = (std::max)(maxV, primary.samples[i].value);
            sum += primary.samples[i].value;
        }
        const double avgV = sum / static_cast<double>(primary.samples.size());
        const double latestV = primary.samples.back().value;
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2)
            << "Latest: " << latestV << " " << unit
            << "  |  Min: " << minV
            << "  |  Max: " << maxV
            << "  |  Avg: " << avgV
            << "  |  Samples: " << primary.samples.size()
            << "  (Scroll=Zoom, Drag=Pan, DblClick=Reset)";
        lblStats_.SetWindowTextW(ToCString(oss.str()));
    }
}

void CMonitorView::OnDeviceSelChanged() {
    PopulateMetricsForSelectedDevice();
    chart_.ResetZoom();
    RefreshChart();
}

void CMonitorView::OnMetricSelChanged() {
    chart_.ResetZoom();
    RefreshChart();
}

void CMonitorView::OnWindowSelChanged() {
    RefreshChart();
}

void CMonitorView::OnResetZoom() {
    chart_.ResetZoom();
}

}  // namespace ui
}  // namespace idms
