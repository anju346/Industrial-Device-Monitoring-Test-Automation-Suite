#include "idms/ui/ConfigAndAdminView.h"

#include <sstream>

#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

namespace Permissions = idms::domain::Permissions;

namespace {
static const UINT kIdSettingsList = 49001;
static const UINT kIdBtnSaveSet   = 49002;
static const UINT kIdBtnRefresh   = 49003;
static const UINT kIdUsersList    = 49004;
static const UINT kIdBtnCreateUsr = 49005;
static const UINT kIdBtnToggleUsr = 49006;
static const int kPad             = 10;
}  // namespace

BEGIN_MESSAGE_MAP(CConfigAndAdminView, CWnd)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_NOTIFY(LVN_ITEMCHANGED, kIdSettingsList, &CConfigAndAdminView::OnSettingSelChanged)
    ON_BN_CLICKED(kIdBtnSaveSet, &CConfigAndAdminView::OnSaveSetting)
    ON_BN_CLICKED(kIdBtnRefresh, &CConfigAndAdminView::OnRefreshAll)
    ON_BN_CLICKED(kIdBtnCreateUsr, &CConfigAndAdminView::OnCreateUser)
    ON_BN_CLICKED(kIdBtnToggleUsr, &CConfigAndAdminView::OnToggleUserActive)
END_MESSAGE_MAP()

CConfigAndAdminView::CConfigAndAdminView(AppBootstrap& bootstrap)
    : bootstrap_(bootstrap) {
    bgWindowBrush_.CreateSolidBrush(ThemeColors::kBgWindow);
    bgInputBrush_.CreateSolidBrush(ThemeColors::kBgInput);
}

BOOL CConfigAndAdminView::CreateView(CWnd* parent, UINT nID) {
    CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursorW(nullptr, IDC_ARROW));
    return Create(cls, L"ConfigAndAdmin", WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 900, 600), parent, nID);
}

int CConfigAndAdminView::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CWnd::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }
    fonts_.EnsureCreated(this);

    // Upper section: System Settings
    lblSettingsTitle_.Create(L"System Configuration (SQLite app_settings)", WS_CHILD | WS_VISIBLE, CRect(0, 0, 380, 20), this);
    settingsList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        CRect(0, 0, 880, 180),
        this,
        kIdSettingsList);
    settingsList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    settingsList_.SetBkColor(ThemeColors::kBgPanel);
    settingsList_.SetTextBkColor(ThemeColors::kBgPanel);
    settingsList_.SetTextColor(ThemeColors::kTextPrimary);
    settingsList_.InsertColumn(0, L"Key", LVCFMT_LEFT, 230);
    settingsList_.InsertColumn(1, L"Value", LVCFMT_LEFT, 150);
    settingsList_.InsertColumn(2, L"Type", LVCFMT_LEFT, 75);
    settingsList_.InsertColumn(3, L"Category", LVCFMT_LEFT, 105);
    settingsList_.InsertColumn(4, L"Description", LVCFMT_LEFT, 320);

    lblKey_.Create(L"Key:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 38, 20), this);
    editKey_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 210, 23), this, 49101);
    lblVal_.Create(L"Value:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 44, 20), this);
    editVal_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 180, 23), this, 49102);
    btnSaveSetting_.Create(L"Update Setting", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 114, 26), this, kIdBtnSaveSet);
    btnRefresh_.Create(L"Refresh All", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 92, 26), this, kIdBtnRefresh);

    // Lower section: User Admin & RBAC
    lblUsersTitle_.Create(L"User Administration & RBAC (Windows CNG PBKDF2-SHA256)", WS_CHILD | WS_VISIBLE, CRect(0, 0, 440, 20), this);
    usersList_.Create(
        WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        CRect(0, 0, 880, 180),
        this,
        kIdUsersList);
    usersList_.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    usersList_.SetBkColor(ThemeColors::kBgPanel);
    usersList_.SetTextBkColor(ThemeColors::kBgPanel);
    usersList_.SetTextColor(ThemeColors::kTextPrimary);
    usersList_.InsertColumn(0, L"ID", LVCFMT_RIGHT, 46);
    usersList_.InsertColumn(1, L"Username", LVCFMT_LEFT, 120);
    usersList_.InsertColumn(2, L"Display Name", LVCFMT_LEFT, 180);
    usersList_.InsertColumn(3, L"Role", LVCFMT_LEFT, 110);
    usersList_.InsertColumn(4, L"Active", LVCFMT_CENTER, 68);
    usersList_.InsertColumn(5, L"Failed", LVCFMT_RIGHT, 62);
    usersList_.InsertColumn(6, L"Last Login (UTC)", LVCFMT_LEFT, 175);

    lblUser_.Create(L"User:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 40, 20), this);
    editUser_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 105, 23), this, 49201);
    lblDisplay_.Create(L"Name:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 44, 20), this);
    editDisplay_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, CRect(0, 0, 135, 23), this, 49202);
    lblPass_.Create(L"Password:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 68, 20), this);
    editPass_.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL, CRect(0, 0, 120, 23), this, 49203);
    lblRole_.Create(L"Role:", WS_CHILD | WS_VISIBLE, CRect(0, 0, 38, 20), this);
    comboRole_.Create(WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, CRect(0, 0, 120, 140), this, 49204);
    btnCreateUser_.Create(L"Create User", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 96, 26), this, kIdBtnCreateUsr);
    btnToggleActive_.Create(L"Toggle Active", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, CRect(0, 0, 104, 26), this, kIdBtnToggleUsr);

    lblSettingsTitle_.SetFont(&fonts_.SemiBold());
    lblUsersTitle_.SetFont(&fonts_.SemiBold());
    lblKey_.SetFont(&fonts_.Body());
    lblVal_.SetFont(&fonts_.Body());
    lblUser_.SetFont(&fonts_.Body());
    lblDisplay_.SetFont(&fonts_.Body());
    lblPass_.SetFont(&fonts_.Body());
    lblRole_.SetFont(&fonts_.Body());
    settingsList_.SetFont(&fonts_.Body());
    usersList_.SetFont(&fonts_.Body());
    editKey_.SetFont(&fonts_.Body());
    editVal_.SetFont(&fonts_.Body());
    editUser_.SetFont(&fonts_.Body());
    editDisplay_.SetFont(&fonts_.Body());
    editPass_.SetFont(&fonts_.Body());
    comboRole_.SetFont(&fonts_.Body());
    btnSaveSetting_.SetFont(&fonts_.SemiBold());
    btnRefresh_.SetFont(&fonts_.SemiBold());
    btnCreateUser_.SetFont(&fonts_.SemiBold());
    btnToggleActive_.SetFont(&fonts_.SemiBold());

    RefreshSettings();
    RefreshUsers();
    SyncPermissions();
    return 0;
}

void CConfigAndAdminView::OnSize(UINT nType, int cx, int cy) {
    CWnd::OnSize(nType, cx, cy);
    if (!::IsWindow(settingsList_.GetSafeHwnd())) {
        return;
    }

    const int w = (cx > 2 * kPad) ? (cx - 2 * kPad) : 100;
    const int halfH = (cy > 180) ? ((cy - 148) / 2) : 100;

    int y = kPad;
    lblSettingsTitle_.MoveWindow(kPad, y, w, 20);
    y += 22;
    settingsList_.MoveWindow(kPad, y, w, halfH);
    y += halfH + 8;

    int x = kPad;
    lblKey_.MoveWindow(x, y + 3, 36, 20); x += 38;
    editKey_.MoveWindow(x, y + 1, 220, 23); x += 232;
    lblVal_.MoveWindow(x, y + 3, 44, 20); x += 46;
    editVal_.MoveWindow(x, y + 1, 180, 23); x += 192;
    btnSaveSetting_.MoveWindow(x, y - 1, 114, 26); x += 122;
    btnRefresh_.MoveWindow(x, y - 1, 92, 26);
    y += 38;

    lblUsersTitle_.MoveWindow(kPad, y, w, 20);
    y += 22;
    const int userListH = (cy > y + 48 + kPad) ? (cy - y - 48 - kPad) : 100;
    usersList_.MoveWindow(kPad, y, w, userListH);
    y += userListH + 8;

    int ux = kPad;
    lblUser_.MoveWindow(ux, y + 3, 38, 20); ux += 40;
    editUser_.MoveWindow(ux, y + 1, 100, 23); ux += 110;
    lblDisplay_.MoveWindow(ux, y + 3, 44, 20); ux += 46;
    editDisplay_.MoveWindow(ux, y + 1, 125, 23); ux += 135;
    lblPass_.MoveWindow(ux, y + 3, 66, 20); ux += 68;
    editPass_.MoveWindow(ux, y + 1, 115, 23); ux += 125;
    lblRole_.MoveWindow(ux, y + 3, 36, 20); ux += 38;
    comboRole_.MoveWindow(ux, y, 115, 140); ux += 125;
    btnCreateUser_.MoveWindow(ux, y - 1, 96, 26); ux += 102;
    btnToggleActive_.MoveWindow(ux, y - 1, 104, 26);
}

BOOL CConfigAndAdminView::OnEraseBkgnd(CDC* pDC) {
    CRect rc;
    GetClientRect(&rc);
    pDC->FillRect(&rc, &bgWindowBrush_);
    return TRUE;
}

HBRUSH CConfigAndAdminView::OnCtlColor(CDC* pDC, CWnd* /*pWnd*/, UINT nCtlColor) {
    if (nCtlColor == CTLCOLOR_EDIT) {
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

void CConfigAndAdminView::RefreshSettings() {
    if (!::IsWindow(settingsList_.GetSafeHwnd())) {
        return;
    }
    auto res = bootstrap_.Config().GetAllSettings();
    if (res.IsError()) {
        return;
    }
    settings_ = res.Value();
    settingsList_.SetRedraw(FALSE);
    settingsList_.DeleteAllItems();
    for (int i = 0; i < static_cast<int>(settings_.size()); ++i) {
        const auto& s = settings_[static_cast<std::size_t>(i)];
        settingsList_.InsertItem(i, ToCString(s.key));
        settingsList_.SetItemText(i, 1, ToCString(s.value));
        settingsList_.SetItemText(i, 2, ToCString(s.valueType));
        settingsList_.SetItemText(i, 3, ToCString(s.category));
        settingsList_.SetItemText(i, 4, ToCString(s.description));
    }
    settingsList_.SetRedraw(TRUE);
    settingsList_.Invalidate(FALSE);
}

void CConfigAndAdminView::RefreshUsers() {
    if (!::IsWindow(usersList_.GetSafeHwnd())) {
        return;
    }
    const bool isAdmin = bootstrap_.Auth().HasPermission(Permissions::kUserAdmin);
    usersList_.SetRedraw(FALSE);
    usersList_.DeleteAllItems();
    users_.clear();
    roles_.clear();
    comboRole_.ResetContent();

    if (isAdmin) {
        auto rolesRes = bootstrap_.Auth().ListRoles();
        if (rolesRes.IsOk()) {
            roles_ = rolesRes.Value();
            for (std::size_t i = 0U; i < roles_.size(); ++i) {
                comboRole_.AddString(ToCString(roles_[i].name));
            }
            if (!roles_.empty()) {
                comboRole_.SetCurSel(0);
            }
        }
        auto usersRes = bootstrap_.Auth().ListUsers();
        if (usersRes.IsOk()) {
            users_ = usersRes.Value();
            for (int i = 0; i < static_cast<int>(users_.size()); ++i) {
                const auto& u = users_[static_cast<std::size_t>(i)];
                std::ostringstream idOss, failOss;
                idOss << u.userId;
                failOss << u.failedAttempts;
                usersList_.InsertItem(i, ToCString(idOss.str()));
                usersList_.SetItemText(i, 1, ToCString(u.username));
                usersList_.SetItemText(i, 2, ToCString(u.displayName));
                usersList_.SetItemText(i, 3, ToCString(u.roleName));
                usersList_.SetItemText(i, 4, u.isActive ? L"YES" : L"NO");
                usersList_.SetItemText(i, 5, ToCString(failOss.str()));
                usersList_.SetItemText(i, 6, ToCString(u.lastLoginUtc));
            }
        }
    }
    usersList_.SetRedraw(TRUE);
    usersList_.Invalidate(FALSE);
}

void CConfigAndAdminView::SyncPermissions() {
    const auto& auth = bootstrap_.Auth();
    const bool canCfg = auth.HasPermission(Permissions::kConfigWrite);
    const bool isAdmin = auth.HasPermission(Permissions::kUserAdmin);

    btnSaveSetting_.EnableWindow(canCfg);
    editKey_.EnableWindow(canCfg);
    editVal_.EnableWindow(canCfg);

    editUser_.EnableWindow(isAdmin);
    editDisplay_.EnableWindow(isAdmin);
    editPass_.EnableWindow(isAdmin);
    comboRole_.EnableWindow(isAdmin);
    btnCreateUser_.EnableWindow(isAdmin);
    btnToggleActive_.EnableWindow(isAdmin);
}

void CConfigAndAdminView::OnSettingSelChanged(NMHDR* pNMHDR, LRESULT* pResult) {
    auto* nm = reinterpret_cast<LPNMLISTVIEW>(pNMHDR);
    if ((nm->uChanged & LVIF_STATE) && (nm->uNewState & LVIS_SELECTED)) {
        const std::size_t row = static_cast<std::size_t>(nm->iItem);
        if (row < settings_.size()) {
            editKey_.SetWindowTextW(ToCString(settings_[row].key));
            editVal_.SetWindowTextW(ToCString(settings_[row].value));
        }
    }
    *pResult = 0;
}

void CConfigAndAdminView::OnSaveSetting() {
    CString keyW, valW;
    editKey_.GetWindowTextW(keyW);
    editVal_.GetWindowTextW(valW);
    const std::string key = ToUtf8(keyW);
    const std::string val = ToUtf8(valW);
    if (key.empty()) {
        return;
    }

    std::string type = "STRING";
    std::string cat = "GENERAL";
    std::string desc;
    for (std::size_t i = 0U; i < settings_.size(); ++i) {
        if (settings_[i].key == key) {
            type = settings_[i].valueType;
            cat = settings_[i].category;
            desc = settings_[i].description;
            break;
        }
    }
    auto res = bootstrap_.Config().UpdateSetting(bootstrap_.Auth(), key, val, type, cat, desc);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Update Setting", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshSettings();
}

void CConfigAndAdminView::OnRefreshAll() {
    bootstrap_.Config().ReloadCache();
    RefreshSettings();
    RefreshUsers();
    SyncPermissions();
}

void CConfigAndAdminView::OnCreateUser() {
    CString userW, dispW, passW;
    editUser_.GetWindowTextW(userW);
    editDisplay_.GetWindowTextW(dispW);
    editPass_.GetWindowTextW(passW);
    const int rSel = comboRole_.GetCurSel();
    if (rSel < 0 || static_cast<std::size_t>(rSel) >= roles_.size()) {
        MessageBoxW(L"Select a role for the new user.", L"Create User", MB_ICONWARNING | MB_OK);
        return;
    }
    auto res = bootstrap_.Auth().CreateUser(
        ToUtf8(userW),
        ToUtf8(dispW),
        ToUtf8(passW),
        roles_[static_cast<std::size_t>(rSel)].name);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Create User", MB_ICONWARNING | MB_OK);
        return;
    }
    editUser_.SetWindowTextW(L"");
    editDisplay_.SetWindowTextW(L"");
    editPass_.SetWindowTextW(L"");
    RefreshUsers();
}

void CConfigAndAdminView::OnToggleUserActive() {
    const int sel = usersList_.GetNextItem(-1, LVNI_SELECTED);
    if (sel < 0 || static_cast<std::size_t>(sel) >= users_.size()) {
        return;
    }
    const auto& u = users_[static_cast<std::size_t>(sel)];
    auto res = bootstrap_.Auth().SetUserActive(u.userId, !u.isActive);
    if (res.IsError()) {
        MessageBoxW(ToCString(res.GetError().message), L"Toggle User Active", MB_ICONWARNING | MB_OK);
        return;
    }
    RefreshUsers();
}

}  // namespace ui
}  // namespace idms
