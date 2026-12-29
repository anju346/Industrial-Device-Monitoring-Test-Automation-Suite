#ifndef IDMS_UI_TEST_RUNNER_VIEW_H_
#define IDMS_UI_TEST_RUNNER_VIEW_H_

#include <afxcmn.h>
#include <afxwin.h>

#include <string>
#include <vector>

#include "idms/domain/Entities.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Automated Test Execution Engine tab: sequence/device selectors, Start/Pause/
// Resume/Abort controls, live progress bar, step results matrix, run history,
// and correlation-ID filtered live execution console.
class CTestRunnerView : public CWnd {
public:
    explicit CTestRunnerView(AppBootstrap& bootstrap);
    ~CTestRunnerView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void RefreshSelectors();
    void SelectDeviceById(const std::string& deviceId);
    void RefreshRunState();
    void RefreshHistory();
    void SyncPermissions();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);

    afx_msg void OnStartRun();
    afx_msg void OnPauseRun();
    afx_msg void OnResumeRun();
    afx_msg void OnAbortRun();
    afx_msg void OnRefresh();
    afx_msg void OnHistorySelChanged(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnStepCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);

    DECLARE_MESSAGE_MAP()

private:
    void LoadStepResults(const std::string& runId);
    void RefreshConsoleForCorrelation(const std::string& correlationId);

    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgInputBrush_;

    CStatic lblSeq_, lblDev_, lblStatus_, lblStepsTitle_, lblHistTitle_, lblLogTitle_;
    CComboBox comboSeq_, comboDev_;
    CButton btnStart_, btnPause_, btnResume_, btnAbort_, btnRefresh_;
    CProgressCtrl progress_;
    CListCtrl stepList_;
    CListCtrl historyList_;
    CEdit consoleEdit_;

    std::vector<std::string> sequenceIds_;
    std::vector<std::string> deviceIds_;
    std::vector<idms::domain::TestRun> runs_;
    std::vector<idms::domain::TestStepResult> steps_;
    std::string inspectedRunId_;
    std::string inspectedCorrelationId_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_TEST_RUNNER_VIEW_H_
