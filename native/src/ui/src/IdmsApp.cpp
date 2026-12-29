#include "idms/ui/IdmsApp.h"

#include <commctrl.h>

#include "idms/ui/LoginDlg.h"
#include "idms/ui/MainFrm.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

CIdmsApp::CIdmsApp()
    : gdiplusToken_(0U),
      comInitialized_(false) {}

BOOL CIdmsApp::InitInstance() {
    // Initialize Windows Common Controls v6
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES |
                ICC_TREEVIEW_CLASSES | ICC_TAB_CLASSES | ICC_STANDARD_CLASSES;
    ::InitCommonControlsEx(&icc);

    CWinAppEx::InitInstance();

    // Apartment-threaded COM for SHGetKnownFolderPath / CFileDialog
    if (SUCCEEDED(::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        comInitialized_ = true;
    }

    // Initialize GDI+ (used by owner-drawn KPI cards & Phase 7 LiveChartCtrl)
    Gdiplus::GdiplusStartupInput gdiInput;
    if (Gdiplus::GdiplusStartup(&gdiplusToken_, &gdiInput, nullptr) != Gdiplus::Ok) {
        AfxMessageBox(L"Failed to initialize GDI+ graphics subsystem.", MB_ICONERROR | MB_OK);
        return FALSE;
    }

    SetRegistryKey(L"IndustrialDeviceMonitor");
    InitContextMenuManager();
    InitKeyboardManager();

    // Initialize layered backend composition root (SQLite WAL, repos, services)
    auto initRes = bootstrap_.Initialize();
    if (initRes.IsError()) {
        AfxMessageBox(
            ToCString("Startup failed:\n" + initRes.GetError().message),
            MB_ICONERROR | MB_OK);
        return FALSE;
    }

    // Modal authentication gate before launching background polling or main UI
    CLoginDlg loginDlg(bootstrap_.Auth());
    if (loginDlg.DoModal(nullptr) != IDOK) {
        return FALSE;
    }

    // Start background telemetry ingestion, alarm listener, and simulator polling
    bootstrap_.StartBackgroundWorkers();

    // Create and display primary MFC CFrameWndEx shell
    auto* frame = new CMainFrame(bootstrap_);
    m_pMainWnd = frame;
    if (!frame->CreateMainFrame()) {
        delete frame;
        m_pMainWnd = nullptr;
        return FALSE;
    }

    frame->ShowWindow(SW_SHOWMAXIMIZED);
    frame->UpdateWindow();
    return TRUE;
}

int CIdmsApp::ExitInstance() {
    // Guarantees deterministic reverse-order teardown even when InitInstance returns FALSE
    bootstrap_.Shutdown();

    if (gdiplusToken_ != 0U) {
        Gdiplus::GdiplusShutdown(gdiplusToken_);
        gdiplusToken_ = 0U;
    }
    if (comInitialized_) {
        ::CoUninitialize();
        comInitialized_ = false;
    }
    return CWinAppEx::ExitInstance();
}

}  // namespace ui
}  // namespace idms

// Single global MFC application instance
idms::ui::CIdmsApp theApp;
