#ifndef IDMS_UI_LOGIN_DLG_H_
#define IDMS_UI_LOGIN_DLG_H_

#include <afxwin.h>

#include "idms/app/AuthService.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Genuine MFC/Win32 modal authentication gate (zero business logic inside UI;
// delegates authentication, hashing, and lockout entirely to AuthService).
class CLoginDlg : public CWnd {
public:
    explicit CLoginDlg(idms::app::AuthService& authService);
    ~CLoginDlg() override = default;

    // Runs a clean Win32 modal message loop; returns IDOK on auth success, IDCANCEL otherwise.
    INT_PTR DoModal(CWnd* parent = nullptr);

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnPaint();
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnClose();
    afx_msg void OnLoginClicked();
    afx_msg void OnCancelClicked();
    BOOL PreTranslateMessage(MSG* pMsg) override;

    DECLARE_MESSAGE_MAP()

private:
    static const UINT kIdUserEdit  = 2101;
    static const UINT kIdPassEdit  = 2102;
    static const UINT kIdLoginBtn  = 2103;
    static const UINT kIdCancelBtn = 2104;
    static const UINT kIdStatusLbl = 2105;

    idms::app::AuthService& authService_;
    UiFonts fonts_;
    CBrush bgBrush_;
    CBrush inputBrush_;

    CStatic titleLabel_;
    CStatic subtitleLabel_;
    CStatic userLabel_;
    CEdit userEdit_;
    CStatic passLabel_;
    CEdit passEdit_;
    CStatic errorLabel_;
    CStatic hintLabel_;
    CButton loginBtn_;
    CButton cancelBtn_;

    bool finished_;
    INT_PTR modalResult_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_LOGIN_DLG_H_
