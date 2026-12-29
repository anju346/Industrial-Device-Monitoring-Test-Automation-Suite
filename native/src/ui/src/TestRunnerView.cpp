#include "idms/ui/TestRunnerView.h"

#include <sstream>

#include "idms/core/TimeUtils.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

namespace Permissions = idms::domain::Permissions;
using idms::domain::TestRunStatus;

namespace {
static const UINT kIdComboSeq   = 47001;
static const UINT kIdComboDev   = 47002;
static const UINT kIdBtnStart   = 47003;
static const UINT kIdBtnPause   = 47004;
static const UINT kIdBtnResume  = 47005;
static const UINT kIdBtnAbort   = 47006;
static const UINT kIdBtnRefresh = 47007;
static const UINT kIdProgress   = 47008;
static const UINT kIdStepList   = 47009;
static const UINT kIdHistList   = 47010;
static const UINT kIdConsole    = 47011;
static const int kPad           = 10;
static const int kTopBarH       = 42;
static const int kProgressH     = 34;
static const int kConsoleH      = 155;
}  // namespace

BEGIN_MESSAGE_MAP(CTestRunnerView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_BN_CLICKED(kIdBtnStart, &CTestRunnerView::OnStartRun)
    ON_BN_CLICKED(kIdBtnPause, &CTestRunnerView::OnPauseRun)
    ON_BN_CLICKED(kIdBtnResume, &CTestRunnerView::OnResumeRun)
    ON_BN_CLICKED(kIdBtnAbort, &CTestRunnerView::OnAbortRun)
    ON_BN_CLICKED(kIdBtnRefresh, &CTestRunnerView::OnRefresh)
    ON_NOTIFY(LVN_ITEMCHANGED, kIdHistList, &CTestRunnerView::OnHistorySelChanged)
    ON_NOTIFY(NM_CUSTOMDRAW, kIdStepList, &CTestRunnerView::OnStepCustomDraw)
END_MESSAGE_MAP()

CTestRunnerView::CTestRunnerView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgInputBrush_.CreateSolidBrush(ThemeColors::kBgInput);
}

BOOL CTestRunnerView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"TestRunner", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CTestRunnerView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    lblSeq_.Create(L"Sequence:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 64, 20), this);
    comboSeq_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 220, 200), this, kIdComboSeq);
    lblDev_.Create(L"Target:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 48, 20), this);
    comboDev_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 175, 200), this, kIdComboDev);

    btnStart_.Create(L"Start Run", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 86, 26), this, kIdBtnStart);
    btnPause_.Create(L"Pause", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 66, 26), this, kIdBtnPause);
    btnResume_.Create(L"Resume", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 72, 26), this, kIdBtnResume);
    btnAbort_.Create(L"Abort", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 64, 26), this, kIdBtnAbort);
    btnRefresh_.Create(L"Refresh", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 72, 26), this, kIdBtnRefresh);

    lblStatus_.Create(L"Status: IDLE", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE, CRect(0, 0, 500, 22), this);
    progress_.Create(WS_CHILD | WS_VISIBLE | PBS_SMOOTH, CRect(0, 0, 300, 18), this, kIdProgress);
    progress_.SetRange(0, 100);

    lblStepsTitle_.Create(L"Step Execution Results", WS_CHILD | WS_VISIBLE, CRect(0, 0, 240, 20), this);
    stepList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL,
        CRect(0, 0, 500, 250),
        this,
        kIdStepList);
    stepList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    stepList_.SetBkColor(ThemeColors::kBgPanel);
    stepList_.SetTextBkColor(ThemeColors::kBgPanel);
    stepList_.SetTextColor(ThemeColors::kTextPrimary);
    stepList_.InsertColumn(0, L"#", LVCFMT_RIGHT, 34);
    stepList_.InsertColumn(1, L"Step Name", LVCFMT_LEFT, 165);
    stepList_.InsertColumn(2, L"Result", LVCFMT_CENTER, 64);
    stepList_.InsertColumn(3, L"Measured", LVCFMT_LEFT, 95);
    stepList_.InsertColumn(4, L"Expected", LVCFMT_LEFT, 95);
    stepList_.InsertColumn(5, L"ms", LVCFMT_RIGHT, 52);
    stepList_.InsertColumn(6, L"Error", LVCFMT_LEFT, 150);

    lblHistTitle_.Create(L"Recent Test Runs", WS_CHILD | WS_VISIBLE, CRect(0, 0, 220, 20), this);
    historyList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        CRect(0, 0, 400, 250),
        this,
        kIdHistList);
    historyList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    historyList_.SetBkColor(ThemeColors::kBgPanel);
    historyList_.SetTextBkColor(ThemeColors::kBgPanel);
    historyList_.SetTextColor(ThemeColors::kTextPrimary);
    historyList_.InsertColumn(0, L"Run ID", LVCFMT_LEFT, 125);
    historyList_.InsertColumn(1, L"Sequence", LVCFMT_LEFT, 115);
    historyList_.InsertColumn(2, L"Device", LVCFMT_LEFT, 98);
    historyList_.InsertColumn(3, L"Status", LVCFMT_LEFT, 76);
    historyList_.InsertColumn(4, L"Started (UTC)", LVCFMT_LEFT, 145);

    lblLogTitle_.Create(L"Correlated Live Execution Console", WS_CHILD | WS_VISIBLE, CRect(0, 0, 320, 20), this);
    consoleEdit_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        CRect(0, 0, 880, kConsoleH),
        this,
        kIdConsole);

    lblSeq_.SetFont(&fonts_.SemiBold());
    lblDev_.SetFont(&fonts_.SemiBold());
    comboSeq_.SetFont(&fonts_.Body());
    comboDev_.SetFont(&fonts_.Body());
    btnStart_.SetFont(&fonts_.SemiBold());
    btnPause_.SetFont(&fonts_.SemiBold());
    btnResume_.SetFont(&fonts_.SemiBold());
    btnAbort_.SetFont(&fonts_.SemiBold());
    btnRefresh_.SetFont(&fonts_.SemiBold());
    lblStatus_.SetFont(&fonts_.SemiBold());
    lblStepsTitle_.SetFont(&fonts_.SemiBold());
    lblHistTitle_.SetFont(&fonts_.SemiBold());
    lblLogTitle_.SetFont(&fonts_.SemiBold());
    stepList_.SetFont(&fonts_.Body());
    historyList_.SetFont(&fonts_.Body());
    consoleEdit_.SetFont(&fonts_.Mono());

    RefreshSelectors();
    RefreshHistory();
    RefreshRunState();
    SyncPermissions();
    return 0;
}

void CTestRunnerView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(stepList_.GetSafeHwnd())) {
        return;
    }

    int x = kPad;
    const int y = 10;
    lblSeq_.MoveWindow(x, y + 3, 64, 20); x += 66;
    comboSeq_.MoveWindow(x, y, 220, 200); x += 230;
    lblDev_.MoveWindow(x, y + 3, 46, 20); x += 48;
    comboDev_.MoveWindow(x, y, 165, 200); x += 175;
    btnStart_.MoveWindow(x, y - 1, 86, 26); x += 92;
    btnPause_.MoveWindow(x, y - 1, 66, 26); x += 72;
    btnResume_.MoveWindow(x, y - 1, 72, 26); x += 78;
    btnAbort_.MoveWindow(x, y - 1, 64, 26); x += 70;
    btnRefresh_.MoveWindow(x, y - 1, 72, 26);

    const int statusY = kTopBarH + 4;
    const int availW = (cx > 2 * kPad) ? (cx - 2 * kPad) : 600;
    const int barW = (availW > 520) ? 260 : 140;
    lblStatus_.MoveWindow(kPad, statusY, availW - barW - 12, 22);
    progress_.MoveWindow(kPad + availW - barW, statusY + 2, barW, 18);

    const int midY = statusY + kProgressH;
    const int midH = (cy > midY + kConsoleH + 46) ? (cy - midY - kConsoleH - 46) : 120;
    const int leftW = static_cast<int>(availW * 0.56);
    const int rightX = kPad + leftW + kPad;
    const int rightW = (availW > leftW + kPad) ? (availW - leftW - kPad) : 150;

    lblStepsTitle_.MoveWindow(kPad, midY, leftW, 20);
    stepList_.MoveWindow(kPad, midY + 22, leftW, midH - 22);

    lblHistTitle_.MoveWindow(rightX, midY, rightW, 20);
    historyList_.MoveWindow(rightX, midY + 22, rightW, midH - 22);

    const int logY = midY + midH + 8;
    lblLogTitle_.MoveWindow(kPad, logY, availW, 20);
    consoleEdit_.MoveWindow(kPad, logY + 22, availW, (cy > logY + 28 + kPad) ? (cy - logY - 22 - kPad) : 80);
}

BOOL CTestRunnerView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CTestRunnerView::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor) {
    if (nCtlColor == CTLCOLOR_EDIT ||
        (pWnd != nullptr && pWnd->GetSafeHwnd() == consoleEdit_.GetSafeHwnd())) {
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

void CTestRunnerView::RefreshSelectors() {
    if (!::IsWindow(comboSeq_.GetSafeHwnd())) {
        return;
    }
    const int prevSeq = comboSeq_.GetCurSel();
    std::string prevSeqId = (prevSeq >= 0 && static_cast<std::size_t>(prevSeq) < sequenceIds_.size())
        ? sequenceIds_[static_cast<std::size_t>(prevSeq)] : std::string();

    sequenceIds_.clear();
    comboSeq_.ResetContent();
    auto seqRes = bootstrap_.TestEngine().ListSequences();
    if (seqRes.IsOk()) {
        int restore = 0;
        const auto& seqs = seqRes.Value();
        for (std::size_t i = 0U; i < seqs.size(); ++i) {
            sequenceIds_.push_back(seqs[i].sequenceId);
            comboSeq_.AddString(ToCString(seqs[i].sequenceId + " — " + seqs[i].name));
            if (seqs[i].sequenceId == prevSeqId) {
                restore = static_cast<int>(i);
            }
        }
        if (!sequenceIds_.empty()) {
            comboSeq_.SetCurSel(restore);
        }
    }

    const int prevDev = comboDev_.GetCurSel();
    std::string prevDevId = (prevDev >= 0 && static_cast<std::size_t>(prevDev) < deviceIds_.size())
        ? deviceIds_[static_cast<std::size_t>(prevDev)] : std::string();

    deviceIds_.clear();
    comboDev_.ResetContent();
    const auto snaps = bootstrap_.Devices().GetSnapshots();
    int restoreDev = 0;
    for (std::size_t i = 0U; i < snaps.size(); ++i) {
        deviceIds_.push_back(snaps[i].config.deviceId);
        comboDev_.AddString(ToCString(snaps[i].config.deviceId));
        if (snaps[i].config.deviceId == prevDevId) {
            restoreDev = static_cast<int>(i);
        }
    }
    if (!deviceIds_.empty()) {
        comboDev_.SetCurSel(restoreDev);
    }
}

void CTestRunnerView::SelectDeviceById(const std::string& deviceId) {
    for (std::size_t i = 0U; i < deviceIds_.size(); ++i) {
        if (deviceIds_[i] == deviceId) {
            comboDev_.SetCurSel(static_cast<int>(i));
            break;
        }
    }
}

void CTestRunnerView::RefreshRunState() {
    if (!::IsWindow(lblStatus_.GetSafeHwnd())) {
        return;
    }
    const auto snap = bootstrap_.TestEngine().GetActiveRunSnapshot();
    if (!snap.hasRun) {
        lblStatus_.SetWindowTextW(L"Status: IDLE — Select a sequence and device, then click Start Run.");
        progress_.SetPos(0);
    } else {
        std::ostringstream oss;
        oss << "Status: " << idms::domain::TestRunStatusToString(snap.status)
            << "  |  Run: " << snap.runId
            << "  |  Seq: " << snap.sequenceId
            << "  |  Step " << snap.currentStepIndex << "/" << snap.totalSteps
            << " (Pass: " << snap.passedSteps << ", Fail: " << snap.failedSteps << ")";
        lblStatus_.SetWindowTextW(ToCString(oss.str()));
        const int pct = (snap.totalSteps > 0)
            ? static_cast<int>((snap.currentStepIndex * 100) / snap.totalSteps)
            : 0;
        progress_.SetPos(pct);

        if (inspectedRunId_.empty() ||
            snap.status == TestRunStatus::Running ||
            snap.status == TestRunStatus::Paused) {
            inspectedRunId_ = snap.runId;
            inspectedCorrelationId_ = snap.correlationId;
        }
    }

    if (!inspectedRunId_.empty()) {
        LoadStepResults(inspectedRunId_);
    }
    RefreshConsoleForCorrelation(inspectedCorrelationId_);
    SyncPermissions();
}

void CTestRunnerView::RefreshHistory() {
    if (!::IsWindow(historyList_.GetSafeHwnd())) {
        return;
    }
    auto res = bootstrap_.TestEngine().GetRecentRuns(std::string(), 50U);
    if (res.IsError()) {
        return;
    }
    runs_ = res.Value();
    historyList_.SetRedraw(FALSE);
    historyList_.DeleteAllItems();
    for (int i = 0; i < static_cast<int>(runs_.size()); ++i) {
        const auto& r = runs_[static_cast<std::size_t>(i)];
        historyList_.InsertItem(i, ToCString(r.runId));
        historyList_.SetItemText(i, 1, ToCString(r.sequenceId));
        historyList_.SetItemText(i, 2, ToCString(r.deviceId));
        historyList_.SetItemText(i, 3, ToCString(idms::domain::TestRunStatusToString(r.status)));
        historyList_.SetItemText(i, 4, ToCString(idms::core::FormatUtcIso8601(r.startedAtMs)));
    }
    historyList_.SetRedraw(TRUE);
    historyList_.Invalidate(FALSE);
}

void CTestRunnerView::LoadStepResults(const std::string& runId) {
    auto res = bootstrap_.TestEngine().GetStepResults(runId);
    if (res.IsError()) {
        return;
    }
    steps_ = res.Value();
    stepList_.SetRedraw(FALSE);
    stepList_.DeleteAllItems();
    for (int i = 0; i < static_cast<int>(steps_.size()); ++i) {
        const auto& s = steps_[static_cast<std::size_t>(i)];
        std::ostringstream ordOss, durOss;
        ordOss << s.stepOrder;
        durOss << s.durationMs;
        stepList_.InsertItem(i, ToCString(ordOss.str()));
        stepList_.SetItemText(i, 1, ToCString(s.stepName));
        stepList_.SetItemText(i, 2, s.passed ? L"PASS" : L"FAIL");
        stepList_.SetItemText(i, 3, ToCString(s.measuredVal));
        stepList_.SetItemText(i, 4, ToCString(s.expectedExpr));
        stepList_.SetItemText(i, 5, ToCString(durOss.str()));
        stepList_.SetItemText(i, 6, ToCString(s.errorMessage));
    }
    stepList_.SetRedraw(TRUE);
    stepList_.Invalidate(FALSE);
}

void CTestRunnerView::RefreshConsoleForCorrelation(const std::string& correlationId) {
    const auto logs = bootstrap_.Logger().GetRecentRecords(1000U);
    std::ostringstream oss;
    for (std::size_t i = 0U; i < logs.size(); ++i) {
        const bool matches = correlationId.empty()
            ? (logs[i].component == "TestEngine" || logs[i].component == "TestStep")
            : (logs[i].correlationId == correlationId);
        if (!matches) {
            continue;
        }
        oss << idms::core::FormatUtcIso8601(logs[i].timestampMs)
            << " [" << idms::core::LogLevelToString(logs[i].level) << "] "
            << logs[i].component << ": " << logs[i].message << "\r\n";
    }
    const std::string text = oss.str();
    consoleEdit_.SetWindowTextW(
        text.empty() ? L"No execution logs captured yet for the selected run." : ToCString(text));
    const int len = consoleEdit_.GetWindowTextLengthW();
    consoleEdit_.SetSel(len, len);
}

void CTestRunnerView::SyncPermissions() {
    const bool canRun = bootstrap_.Auth().HasPermission(Permissions::kTestRun);
    const auto snap = bootstrap_.TestEngine().GetActiveRunSnapshot();
    const bool isRunning = snap.hasRun && (snap.status == TestRunStatus::Running || snap.status == TestRunStatus::Queued);
    const bool isPaused = snap.hasRun && (snap.status == TestRunStatus::Paused);

    btnStart_.EnableWindow(canRun && !isRunning && !isPaused);
    btnPause_.EnableWindow(canRun && isRunning);
    btnResume_.EnableWindow(canRun && isPaused);
    btnAbort_.EnableWindow(canRun && (isRunning || isPaused));
}

void CTestRunnerView::OnStartRun() {
    const int sSel = comboSeq_.GetCurSel();
    const int dSel = comboDev_.GetCurSel();
    if (sSel < 0 || dSel < 0 ||
        static_cast<std::size_t>(sSel) >= sequenceIds_.size() ||
        static_cast<std::size_t>(dSel) >= deviceIds_.size()) {
        return;
    }
    auto res = bootstrap_.TestEngine().StartRun(
        bootstrap_.Auth(),
        sequenceIds_[static_cast<std::size_t>(sSel)],
        deviceIds_[static_cast<std::size_t>(dSel)]);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Start Test Run", MB_ICONWARNING | MB_OK);
        return;
    }
    inspectedRunId_ = res.Value();
    RefreshHistory();
    RefreshRunState();
}

void CTestRunnerView::OnPauseRun() {
    auto res = bootstrap_.TestEngine().PauseRun(bootstrap_.Auth());
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Pause Test Run", MB_ICONWARNING | MB_OK);
    }
    RefreshRunState();
}

void CTestRunnerView::OnResumeRun() {
    auto res = bootstrap_.TestEngine().ResumeRun(bootstrap_.Auth());
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Resume Test Run", MB_ICONWARNING | MB_OK);
    }
    RefreshRunState();
}

void CTestRunnerView::OnAbortRun() {
    auto res = bootstrap_.TestEngine().AbortRun(bootstrap_.Auth());
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Abort Test Run", MB_ICONWARNING | MB_OK);
    }
    RefreshRunState();
}

void CTestRunnerView::OnRefresh() {
    RefreshSelectors();
    RefreshHistory();
    RefreshRunState();
}

void CTestRunnerView::OnHistorySelChanged(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* nm = reinterpret_cast<LPNMLISTVIEW>(pNMHDR);
    if ((nm->uChanged & LVIF_STATE) && (nm->uNewState & LVIS_SELECTED)) {
        const std::size_t row = static_cast<std::size_t>(nm->iItem);
        if (row < runs_.size()) {
            inspectedRunId_ = runs_[row].runId;
            inspectedCorrelationId_ = runs_[row].correlationId;
            LoadStepResults(inspectedRunId_);
            RefreshConsoleForCorrelation(inspectedCorrelationId_);
        }
    }
    *pResult = 0;
}

void CTestRunnerView::OnStepCustomDraw(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* cd = reinterpret_cast<LPNMLVCUSTOMDRAW>(pNMHDR);
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        const std::size_t row = static_cast<std::size_t>(cd->nmcd.dwItemSpec);
        cd->clrTextBk = (row % 2U == 0U) ? ThemeColors::kBgPanel : ThemeColors::kBgSurface;
        cd->clrText = ThemeColors::kTextPrimary;
        if (row < steps_.size()) {
            cd->clrText = steps_[row].passed ? ThemeColors::kStatusGreen : ThemeColors::kStatusRed;
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    *pResult = CDRF_DODEFAULT;
}

}  // namespace ui
}  // namespace idms
