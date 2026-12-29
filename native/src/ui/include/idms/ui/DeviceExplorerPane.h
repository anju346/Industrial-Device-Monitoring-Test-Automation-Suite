#ifndef IDMS_UI_DEVICE_EXPLORER_PANE_H_
#define IDMS_UI_DEVICE_EXPLORER_PANE_H_

#include <afxcontrolbars.h>
#include <afxdockablepane.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "idms/app/DeviceManagementService.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

class CDeviceExplorerPane : public CDockablePane {
public:
    CDeviceExplorerPane();
    ~CDeviceExplorerPane() override = default;

    void SetSelectionCallback(std::function<void(const std::string&)> callback);
    void RefreshDevices(const std::vector<idms::app::DeviceSnapshot>& snapshots);
    std::string GetSelectedDeviceId() const;

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnPaint();
    afx_msg void OnSetFocus(CWnd* pOldWnd);
    afx_msg void OnTreeSelChanged(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnTreeCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);

    DECLARE_MESSAGE_MAP()

private:
    CTreeCtrl tree_;
    UiFonts fonts_;
    HTREEITEM rootItem_;
    std::map<HTREEITEM, std::string> itemToDeviceId_;
    std::map<std::string, idms::domain::DeviceStatus> deviceStatuses_;
    std::function<void(const std::string&)> onSelected_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_DEVICE_EXPLORER_PANE_H_
