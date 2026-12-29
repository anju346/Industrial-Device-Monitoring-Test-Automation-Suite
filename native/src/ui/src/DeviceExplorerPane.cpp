#include "idms/ui/DeviceExplorerPane.h"

#include "idms/ui/Resource.h"
#include "idms/ui/StringConvert.h"

namespace idms {
namespace ui {

BEGIN_MESSAGE_MAP(CDeviceExplorerPane, CDockablePane)
    ON_WM_CREATE()
    ON_WM_SIZE()
    ON_WM_PAINT()
    ON_WM_SETFOCUS()
    ON_NOTIFY(TVN_SELCHANGED, ID_CTRL_DEVICE_TREE, &CDeviceExplorerPane::OnTreeSelChanged)
    ON_NOTIFY(NM_CUSTOMDRAW, ID_CTRL_DEVICE_TREE, &CDeviceExplorerPane::OnTreeCustomDraw)
END_MESSAGE_MAP()

CDeviceExplorerPane::CDeviceExplorerPane() : rootItem_(nullptr) {}

void CDeviceExplorerPane::SetSelectionCallback(std::function<void(const std::string&)> callback) {
    onSelected_ = std::move(callback);
}

int CDeviceExplorerPane::OnCreate(LPCREATESTRUCT lpCreateStruct) {
    if (CDockablePane::OnCreate(lpCreateStruct) == -1) {
        return -1;
    }

    fonts_.EnsureCreated(this);
    const DWORD style = WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT |
                        TVS_HASBUTTONS | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT;
    tree_.Create(style, CRect(0, 0, 0, 0), this, ID_CTRL_DEVICE_TREE);
    tree_.SetFont(&fonts_.Body());
    tree_.SetBkColor(ThemeColors::kBgPanel);
    tree_.SetTextColor(ThemeColors::kTextPrimary);
    tree_.SetLineColor(ThemeColors::kBorder);

    rootItem_ = tree_.InsertItem(L"Industrial Fleet");
    tree_.Expand(rootItem_, TVE_EXPAND);
    return 0;
}

void CDeviceExplorerPane::OnSize(UINT nType, int cx, int cy) {
    CDockablePane::OnSize(nType, cx, cy);
    if (::IsWindow(tree_.GetSafeHwnd())) {
        tree_.SetWindowPos(nullptr, 1, 1, cx - 2, cy - 2,
                           SWP_NOACTIVATE | SWP_NOZORDER);
    }
}

void CDeviceExplorerPane::OnPaint() {
    CPaintDC dc(this);
    CRect rc;
    GetClientRect(&rc);
    dc.Draw3dRect(rc, ThemeColors::kBorder, ThemeColors::kBorder);
}

void CDeviceExplorerPane::OnSetFocus(CWnd* pOldWnd) {
    CDockablePane::OnSetFocus(pOldWnd);
    tree_.SetFocus();
}

void CDeviceExplorerPane::RefreshDevices(const std::vector<idms::app::DeviceSnapshot>& snapshots) {
    if (!::IsWindow(tree_.GetSafeHwnd())) {
        return;
    }

    const std::string prevSelected = GetSelectedDeviceId();
    tree_.SetRedraw(FALSE);
    tree_.DeleteAllItems();
    itemToDeviceId_.clear();
    deviceStatuses_.clear();

    rootItem_ = tree_.InsertItem(L"Industrial Fleet");
    HTREEITEM toSelect = nullptr;

    for (std::size_t i = 0U; i < snapshots.size(); ++i) {
        const idms::app::DeviceSnapshot& snap = snapshots[i];
        std::string label = snap.config.name + " [" +
                            idms::domain::DeviceStatusToString(snap.status) + "]";
        HTREEITEM item = tree_.InsertItem(ToCString(label), rootItem_);
        itemToDeviceId_[item] = snap.config.deviceId;
        deviceStatuses_[snap.config.deviceId] = snap.status;

        if (!prevSelected.empty() && prevSelected == snap.config.deviceId) {
            toSelect = item;
        }
    }

    tree_.Expand(rootItem_, TVE_EXPAND);
    if (toSelect != nullptr) {
        tree_.SelectItem(toSelect);
    }
    tree_.SetRedraw(TRUE);
    tree_.Invalidate();
}

std::string CDeviceExplorerPane::GetSelectedDeviceId() const {
    if (!::IsWindow(tree_.GetSafeHwnd())) {
        return std::string();
    }
    const HTREEITEM sel = tree_.GetSelectedItem();
    const auto it = itemToDeviceId_.find(sel);
    return (it == itemToDeviceId_.end()) ? std::string() : it->second;
}

void CDeviceExplorerPane::OnTreeSelChanged(NMHDR* pNMHDR, LRESULT* pResult) {
    idms::core::Unused(pNMHDR);
    *pResult = 0;
    if (onSelected_) {
        const std::string devId = GetSelectedDeviceId();
        if (!devId.empty()) {
            onSelected_(devId);
        }
    }
}

void CDeviceExplorerPane::OnTreeCustomDraw(NMHDR* pNMHDR, LRESULT* pResult) {
    NMTVCUSTOMDRAW* cd = reinterpret_cast<NMTVCUSTOMDRAW*>(pNMHDR);
    if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
        *pResult = CDRF_NOTIFYITEMDRAW;
        return;
    }
    if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        const HTREEITEM item = reinterpret_cast<HTREEITEM>(cd->nmcd.dwItemSpec);
        const auto it = itemToDeviceId_.find(item);
        if (it != itemToDeviceId_.end()) {
            const auto stIt = deviceStatuses_.find(it->second);
            if (stIt != deviceStatuses_.end()) {
                cd->clrText = ColorForDeviceStatus(stIt->second);
            }
        } else {
            cd->clrText = ThemeColors::kTextPrimary;
        }
        *pResult = CDRF_DODEFAULT;
        return;
    }
    *pResult = CDRF_DODEFAULT;
}

}  // namespace ui
}  // namespace idms
