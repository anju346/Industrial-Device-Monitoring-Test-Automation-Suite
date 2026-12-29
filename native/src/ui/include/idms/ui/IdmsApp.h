#ifndef IDMS_UI_IDMS_APP_H_
#define IDMS_UI_IDMS_APP_H_

#include <afxwinappex.h>
#include <objidl.h>
#include <gdiplus.h>

#include "idms/ui/AppBootstrap.h"

namespace idms {
namespace ui {

// Native MFC CWinAppEx entry point managing COM, GDI+, AppBootstrap lifecycle,
// modal CLoginDlg authentication gate, and CMainFrame creation/teardown.
class CIdmsApp : public CWinAppEx {
public:
    CIdmsApp();
    ~CIdmsApp() override = default;

    BOOL InitInstance() override;
    int ExitInstance() override;

private:
    ULONG_PTR gdiplusToken_;
    bool comInitialized_;
    AppBootstrap bootstrap_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_IDMS_APP_H_
