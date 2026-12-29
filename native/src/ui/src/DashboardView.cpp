#include "idms/ui/DashboardView.h"

#include <iomanip>
#include <sstream>
#include <vector>

#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

namespace {
static const UINT kIdPreviewChart = 42001;
static const int kKpiBandHeight = 128;
static const int kPad = 12;
}  // namespace

BEGIN_MESSAGE_MAP(CDashboardView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

CDashboardView::CDashboardView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    cards_[0].label = L"ONLINE DEVICES";
    cards_[0].value = L"0 / 0";
    cards_[0].detail = L"Connected simulators";
    cards_[0].accent = ThemeColors::kStatusGreen;

    cards_[1].label = L"ACTIVE ALARMS";
    cards_[1].value = L"0";
    cards_[1].detail = L"Unacknowledged / active";
    cards_[1].accent = ThemeColors::kStatusRed;

    cards_[2].label = L"INGEST THROUGHPUT";
    cards_[2].value = L"0.0 /s";
    cards_[2].detail = L"SQLite WAL buffered";
    cards_[2].accent = ThemeColors::kStatusCyan;

    cards_[3].label = L"TEST EXECUTION";
    cards_[3].value = L"IDLE";
    cards_[3].detail = L"No active sequence";
    cards_[3].accent = ThemeColors::kAccentBlue;
}

BOOL CDashboardView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"Dashboard", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, CRect(0, 0, 800, 500), parent, nID);
}

int CDashboardView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);
    previewChart_.CreateChart(this, CRect(kPad, kKpiBandHeight, 780, 480), kIdPreviewChart);
    RefreshMetrics();
    RefreshChart();
    return 0;
}

void CDashboardView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (::IsWindow(previewChart_.GetSafeHwnd())) {
        const int chartTop = kKpiBandHeight + 8;
        const int chartH = (cy > chartTop + kPad) ? (cy - chartTop - kPad) : 0;
        const int chartW = (cx > 2 * kPad) ? (cx - 2 * kPad) : 0;
        previewChart_.MoveWindow(kPad, chartTop, chartW, chartH);
    }
}

void CDashboardView::SetSelectedDevice(const std::string& deviceId) {
    if (deviceId.empty() || deviceId == selectedDeviceId_) {
        return;
    }
    selectedDeviceId_ = deviceId;
    selectedMetricKey_.clear();
    selectedMetricUnit_.clear();
    RefreshChart();
}

void CDashboardView::UpdateKpiData() {
    const auto snaps = bootstrap_.Devices().GetSnapshots();
    std::size_t online = 0U;
    std::size_t faults = 0U;
    for (std::size_t i = 0U; i < snaps.size(); ++i) {
        if (snaps[i].status == idms::domain::DeviceStatus::Online ||
            snaps[i].status == idms::domain::DeviceStatus::Warning) {
            ++online;
        }
        if (snaps[i].status == idms::domain::DeviceStatus::Fault) {
            ++faults;
        }
    }
    std::ostringstream devVal;
    devVal << online << " / " << snaps.size();
    cards_[0].value = ToCString(devVal.str());
    std::ostringstream devDet;
    devDet << faults << " in fault state";
    cards_[0].detail = ToCString(devDet.str());
    cards_[0].accent = (faults > 0U) ? ThemeColors::kStatusAmber : ThemeColors::kStatusGreen;

    const std::size_t activeAlarms = bootstrap_.Alarms().ActiveAlarmCount();
    std::ostringstream alarmVal;
    alarmVal << activeAlarms;
    cards_[1].value = ToCString(alarmVal.str());
    cards_[1].accent = (activeAlarms > 0U) ? ThemeColors::kStatusRed : ThemeColors::kStatusGreen;
    cards_[1].detail = (activeAlarms > 0U) ? L"Requires operator review" : L"All rules nominal";

    std::ostringstream rateVal;
    rateVal << std::fixed << std::setprecision(1) << bootstrap_.Monitoring().SamplesPerSecond() << " /s";
    cards_[2].value = ToCString(rateVal.str());
    std::ostringstream totalDet;
    totalDet << bootstrap_.Monitoring().TotalSamplesIngested() << " total samples";
    cards_[2].detail = ToCString(totalDet.str());

    const auto runSnap = bootstrap_.TestEngine().GetActiveRunSnapshot();
    if (runSnap.hasRun) {
        cards_[3].value = ToCString(idms::domain::TestRunStatusToString(runSnap.status));
        std::ostringstream runDet;
        runDet << runSnap.sequenceId << " (" << runSnap.passedSteps << "/" << runSnap.totalSteps << ")";
        cards_[3].detail = ToCString(runDet.str());
        if (runSnap.status == idms::domain::TestRunStatus::Failed ||
            runSnap.status == idms::domain::TestRunStatus::Aborted) {
            cards_[3].accent = ThemeColors::kStatusRed;
        } else if (runSnap.status == idms::domain::TestRunStatus::Passed) {
            cards_[3].accent = ThemeColors::kStatusGreen;
        } else {
            cards_[3].accent = ThemeColors::kAccentBlue;
        }
    } else {
        cards_[3].value = L"IDLE";
        cards_[3].detail = L"Ready to execute sequence";
        cards_[3].accent = ThemeColors::kAccentBlue;
    }

    // Default chart device if none selected yet
    if (selectedDeviceId_.empty() && !snaps.empty()) {
        selectedDeviceId_ = snaps.front().config.deviceId;
    }
    if (selectedMetricKey_.empty() && !selectedDeviceId_.empty()) {
        auto snapRes = bootstrap_.Devices().GetSnapshot(selectedDeviceId_);
        if (snapRes.IsOk() && !snapRes.Value().config.metrics.empty()) {
            selectedMetricKey_ = snapRes.Value().config.metrics.front().metricKey;
            selectedMetricUnit_ = snapRes.Value().config.metrics.front().unit;
        }
    }
}

void CDashboardView::RefreshMetrics() {
    UpdateKpiData();
    if (::IsWindow(GetSafeHwnd())) {
        CRect rc;
        GetClientRect(&rc);
        CRect kpiRect(0, 0, rc.Width(), kKpiBandHeight + 8);
        InvalidateRect(&kpiRect, FALSE);
    }
}

void CDashboardView::RefreshChart() {
    if (selectedDeviceId_.empty() || selectedMetricKey_.empty()) {
        UpdateKpiData();
    }
    if (selectedDeviceId_.empty() || selectedMetricKey_.empty() ||
        !::IsWindow(previewChart_.GetSafeHwnd())) {
        return;
    }

    ChartSeries primary;
    primary.label = selectedDeviceId_ + "." + selectedMetricKey_;
    primary.unit = selectedMetricUnit_;
    primary.color = ThemeColors::kStatusCyan;
    primary.samples = bootstrap_.Monitoring().GetLatestSamples(
        selectedDeviceId_, selectedMetricKey_, 180U);

    // Pull first enabled High alarm rule on this device/metric for threshold markers
    bool hasWarn = false;
    double warnVal = 0.0;
    bool hasCrit = false;
    double critVal = 0.0;
    auto rulesRes = bootstrap_.Alarms().ListRulesForDevice(selectedDeviceId_);
    if (rulesRes.IsOk()) {
        const auto& rules = rulesRes.Value();
        for (std::size_t i = 0U; i < rules.size(); ++i) {
            if (rules[i].enabled && rules[i].metricKey == selectedMetricKey_) {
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

    previewChart_.SetTitle("Live Preview — " + selectedDeviceId_ + " / " + selectedMetricKey_);
    previewChart_.SetThresholds(hasWarn, warnVal, hasCrit, critVal);
    std::vector<ChartSeries> series;
    series.push_back(primary);
    previewChart_.SetSeries(series);
}

void CDashboardView::DrawKpiCard(CDC& dc, const CRect& rect, const KpiCard& card) {
    CBrush bg(ThemeColors::kBgPanel);
    CPen border(PS_SOLID, 1, ThemeColors::kBorder);
    CBrush* oldBrush = dc.SelectObject(&bg);
    CPen* oldPen = dc.SelectObject(&border);
    dc.Rectangle(&rect);

    CRect accentBar(rect.left + 1, rect.top + 1, rect.right - 1, rect.top + 5);
    CBrush accent(card.accent);
    dc.FillRect(&accentBar, &accent);

    dc.SetBkMode(TRANSPARENT);

    CFont* oldFont = dc.SelectObject(&fonts_.SemiBold());
    dc.SetTextColor(ThemeColors::kTextMuted);
    CRect lblRc(rect.left + 14, rect.top + 14, rect.right - 12, rect.top + 32);
    dc.DrawTextW(card.label, &lblRc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    dc.SelectObject(&fonts_.KpiValue());
    dc.SetTextColor(ThemeColors::kTextPrimary);
    CRect valRc(rect.left + 14, rect.top + 34, rect.right - 12, rect.top + 76);
    dc.DrawTextW(card.value, &valRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    dc.SelectObject(&fonts_.Body());
    dc.SetTextColor(card.accent);
    CRect detRc(rect.left + 14, rect.top + 78, rect.right - 12, rect.bottom - 10);
    dc.DrawTextW(card.detail, &detRc, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    dc.SelectObject(oldFont);
    dc.SelectObject(oldPen);
    dc.SelectObject(oldBrush);
}

BOOL CDashboardView::OnEraseBkgnd(CDC* /*pDC*/) {
    return TRUE;
}

void CDashboardView::OnPaint() {
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);

    CDC memDc;
    memDc.CreateCompatibleDC(&dc);
    CBitmap bmp;
    bmp.CreateCompatibleBitmap(&dc, rc.Width(), rc.Height());
    CBitmap* oldBmp = memDc.SelectObject(&bmp);

    CBrush bg(ThemeColors::kBgWindow);
    memDc.FillRect(&rc, &bg);

    const int gap = 12;
    const int totalW = rc.Width() - 2 * kPad - 3 * gap;
    if (totalW > 80) {
        const int cardW = totalW / 4;
        for (int i = 0; i < 4; ++i) {
            const int x = kPad + i * (cardW + gap);
            CRect cardRc(x, kPad, x + cardW, kKpiBandHeight - 4);
            DrawKpiCard(memDc, cardRc, cards_[i]);
        }
    }

    dc.BitBlt(0, 0, rc.Width(), rc.Height(), &memDc, 0, 0, SRCCOPY);
    memDc.SelectObject(oldBmp);
}

}  // namespace ui
}  // namespace idms
