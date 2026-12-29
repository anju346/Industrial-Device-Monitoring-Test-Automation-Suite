#ifndef IDMS_UI_CONFIG_AND_ADMIN_VIEW_H_
#define IDMS_UI_CONFIG_AND_ADMIN_VIEW_H_

#include <afxcmn.h>
#include <afxwin.h>

#include <vector>

#include "idms/domain/Entities.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Configuration Management & User Administration (RBAC) tab.
// Upper section: SQLite-backed app_settings editor (CONFIG_WRITE).
// Lower section: User accounts CRUD & activation toggle (USER_ADMIN).
class CConfigAndAdminView : public CWnd {
public:
    explicit CConfigAndAdminView(AppBootstrap& bootstrap);
    ~CConfigAndAdminView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void RefreshSettings();
    void RefreshUsers();
    void SyncPermissions();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);

    afx_msg void OnSettingSelChanged(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnSaveSetting();
    afx_msg void OnRefreshAll();
    afx_msg void OnCreateUser();
    afx_msg void OnToggleUserActive();

    DECLARE_MESSAGE_MAP()

private:
    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgInputBrush_;

    // Settings section
    CStatic lblSettingsTitle_, lblKey_, lblVal_;
    CListCtrl settingsList_;
    CEdit editKey_, editVal_;
    CButton btnSaveSetting_, btnRefresh_;

    // Users section
    CStatic lblUsersTitle_, lblUser_, lblDisplay_, lblPass_, lblRole_;
    CListCtrl usersList_;
    CEdit editUser_, editDisplay_, editPass_;
    CComboBox comboRole_;
    CButton btnCreateUser_, btnToggleActive_;

    std::vector<idms::domain::AppSetting> settings_;
    std::vector<idms::domain::UserAccount> users_;
    std::vector<idms::domain::Role> roles_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_CONFIG_AND_ADMIN_VIEW_H_
