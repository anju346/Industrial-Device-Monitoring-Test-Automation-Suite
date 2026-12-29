#ifndef IDMS_UI_DEVICES_VIEW_H_
#define IDMS_UI_DEVICES_VIEW_H_

#include <afxcmn.h>
#include <afxwin.h>

#include <string>
#include <vector>

#include "idms/app/DeviceManagementService.h"
#include "idms/ui/AppBootstrap.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Device Management tab: live status table, CRUD editor, connection/maintenance
// controls, and simulated hardware Fault Injection panel (RBAC-enforced).
class CDevicesView : public CWnd {
public:
    explicit CDevicesView(AppBootstrap& bootstrap);
    ~CDevicesView() override = default;

    BOOL CreateView(CWnd* parent, UINT nID);
    void RefreshDevices();
    void SelectDeviceById(const std::string& deviceId);
    void SyncPermissions();

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
    afx_msg void OnListItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnListCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);

    afx_msg void OnConnect();
    afx_msg void OnDisconnect();
    afx_msg void OnEnterMaint();
    afx_msg void OnExitMaint();
    afx_msg void OnSaveDevice();
    afx_msg void OnDeleteDevice();
    afx_msg void OnInjectFault();
    afx_msg void OnClearFaults();

    DECLARE_MESSAGE_MAP()

private:
    std::string GetSelectedDeviceId() const;
    void PopulateFormFromSelected();

    AppBootstrap& bootstrap_;
    UiFonts fonts_;
    CBrush bgWindowBrush_;
    CBrush bgPanelBrush_;
    CBrush bgInputBrush_;

    CListCtrl list_;
    std::vector<idms::app::DeviceSnapshot> snapshots_;

    // Action buttons
    CButton btnConnect_;
    CButton btnDisconnect_;
    CButton btnEnterMaint_;
    CButton btnExitMaint_;

    // Device CRUD editor
    CStatic grpDevice_;
    CStatic lblId_, lblName_, lblProto_, lblEndpoint_, lblInterval_;
    CEdit editId_, editName_, editEndpoint_, editInterval_;
    CComboBox comboProto_;
    CButton chkSimulated_;
    CButton btnSaveDevice_, btnDeleteDevice_;

    // Fault Injection controls
    CStatic grpFault_;
    CStatic lblFaultType_, lblFaultMetric_, lblFaultMag_, lblFaultPolls_;
    CComboBox comboFaultType_;
    CEdit editFaultMetric_, editFaultMag_, editFaultPolls_;
    CButton btnInjectFault_, btnClearFaults_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_DEVICES_VIEW_H_
