#include "idms/ui/LoginDlg.h"

#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

BEGIN_MESSAGE_MAP(CLoginDlg, CWnd)
    ON_WM_CREATE()
    ON_WM_PAINT()
    ON_WM_CTLCOLOR()
    ON_WM_CLOSE()
    ON_BN_CLICKED(kIdLoginBtn, &CLoginDlg::OnLoginClicked)
    ON_BN_CLICKED(kIdCancelBtn, &CLoginDlg::OnCancelClicked)
END_MESSAGE_MAP()

CLoginDlg::CLoginDlg(idms::app::AuthService& authService)
    : authService_(authService),
      bgBrush_(ThemeColors::kBgWindow),
      inputBrush_(ThemeColors::kBgInput),
      finished_(false),
      modalResult_(IDCANCEL) {}

INT_PTR CLoginDlg::DoModal(CWnd* parent) {
    const LPCTSTR className = AfxRegisterWndClass(
        CS_HREDRAW | CS_VREDRAW,
        ::LoadCursorW(nullptr, IDC_ARROW),
        nullptr,
        nullptr);

    const int width = 440;
    const int height = 340;
    const int screenW = ::GetSystemMetrics(SM_CXSCREEN);
    const int screenH = ::GetSystemMetrics(SM_CYSCREEN);
    const int x = (screenW - width) / 2;
    const int y = (screenH - height) / 2;

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    const DWORD exStyle = WS_EX_DLGMODALFRAME;

    if (!CreateEx(exStyle, className,
                  L"Sign In \u2014 Industrial Device Monitoring Suite",
                  style, x, y, width, height,
                  parent != nullptr ? parent->GetSafeHwnd() : nullptr, nullptr)) {
        return IDCANCEL;
    }

    if (parent != nullptr && ::IsWindow(parent->GetSafeHwnd())) {
        parent->EnableWindow(FALSE);
    }

    finished_ = false;
    modalResult_ = IDCANCEL;
    userEdit_.SetFocus();

    MSG msg;
    while (!finished_ && ::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!PreTranslateMessage(&msg)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
    }

    if (parent != nullptr && ::IsWindow(parent->GetSafeHwnd())) {
        parent->EnableWindow(TRUE);
        parent->SetForegroundWindow();
    }

    if (::IsWindow(GetSafeHwnd())) {
        DestroyWindow();
    }
    return modalResult_;
}

int CLoginDlg::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    fonts_.EnsureCreated(this);

    titleLabel_.Create(L"Industrial Device Monitoring", WS_CHILD | WS_VISIBLE,
                       CRect(32, 24, 396, 52), this);
    titleLabel_.SetFont(&fonts_.Title());

    subtitleLabel_.Create(L"Test Automation Suite \u2014 Authenticate to continue",
                          WS_CHILD | WS_VISIBLE, CRect(32, 54, 396, 74), this);
    subtitleLabel_.SetFont(&fonts_.Body());

    userLabel_.Create(L"Username", WS_CHILD | WS_VISIBLE, CRect(32, 92, 396, 110), this);
    userLabel_.SetFont(&fonts_.SemiBold());

    userEdit_.CreateEx(WS_EX_CLIENTEDGE, L"EDIT", L"engineer",
                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                       CRect(32, 114, 396, 142), this, kIdUserEdit);
    userEdit_.SetFont(&fonts_.Body());

    passLabel_.Create(L"Password", WS_CHILD | WS_VISIBLE, CRect(32, 154, 396, 172), this);
    passLabel_.SetFont(&fonts_.SemiBold());

    passEdit_.CreateEx(WS_EX_CLIENTEDGE, L"EDIT", L"Eng@123",
                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                       CRect(32, 176, 396, 204), this, kIdPassEdit);
    passEdit_.SetFont(&fonts_.Body());

    errorLabel_.Create(L"", WS_CHILD | WS_VISIBLE, CRect(32, 212, 396, 232), this, kIdStatusLbl);
    errorLabel_.SetFont(&fonts_.Body());

    hintLabel_.Create(L"Demo: admin/Admin@123  |  engineer/Eng@123  |  viewer/View@123",
                      WS_CHILD | WS_VISIBLE, CRect(32, 234, 396, 252), this);
    hintLabel_.SetFont(&fonts_.Body());

    loginBtn_.Create(L"Sign In", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                     CRect(208, 260, 298, 292), this, kIdLoginBtn);
    loginBtn_.SetFont(&fonts_.SemiBold());

    cancelBtn_.Create(L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                      CRect(308, 260, 396, 292), this, kIdCancelBtn);
    cancelBtn_.SetFont(&fonts_.Body());

    return 0;
}

void CLoginDlg::OnPaint() {
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    dc.FillSolidRect(rc, ThemeColors::kBgWindow);

    CPen borderPen(PS_SOLID, 1, ThemeColors::kBorder);
    CPen* oldPen = dc.SelectObject(&borderPen);
    dc.MoveTo(32, 82);
    dc.LineTo(396, 82);
    dc.SelectObject(oldPen);
}

HBRUSH CLoginDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor) {
    const UINT id = (pWnd != nullptr) ? static_cast<UINT>(pWnd->GetDlgCtrlID()) : 0U;
    if (nCtlColor == CTLCOLOR_EDIT) {
        pDC->SetTextColor(ThemeColors::kTextPrimary);
        pDC->SetBkColor(ThemeColors::kBgInput);
        return static_cast<HBRUSH>(inputBrush_.GetSafeHandle());
    }
    if (nCtlColor == CTLCOLOR_STATIC) {
        pDC->SetBkColor(ThemeColors::kBgWindow);
        if (id == kIdStatusLbl) {
            pDC->SetTextColor(ThemeColors::kStatusRed);
        } else if (pWnd == &subtitleLabel_ || pWnd == &hintLabel_) {
            pDC->SetTextColor(ThemeColors::kTextMuted);
        } else {
            pDC->SetTextColor(ThemeColors::kTextPrimary);
        }
        return static_cast<HBRUSH>(bgBrush_.GetSafeHandle());
    }
    return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

BOOL CLoginDlg::PreTranslateMessage(MSG* pMsg) {
    if (pMsg->message == WM_KEYDOWN) {
        if (pMsg->wParam == VK_RETURN) {
            OnLoginClicked();
            return TRUE;
        }
        if (pMsg->wParam == VK_ESCAPE) {
            OnCancelClicked();
            return TRUE;
        }
    }
    return ::IsDialogMessageW(GetSafeHwnd(), pMsg);
}

void CLoginDlg::OnClose() {
    OnCancelClicked();
}

void CLoginDlg::OnLoginClicked() {
    CString userText;
    CString passText;
    userEdit_.GetWindowTextW(userText);
    passEdit_.GetWindowTextW(passText);

    auto res = authService_.Login(ToUtf8(userText), ToUtf8(passText));
    if (res.IsError()) {
        errorLabel_.SetWindowTextW(ToCString(res.GetError().message));
        return;
    }

    modalResult_ = IDOK;
    finished_ = true;
}

void CLoginDlg::OnCancelClicked() {
    modalResult_ = IDCANCEL;
    finished_ = true;
}

}  // namespace ui
}  // namespace idms
