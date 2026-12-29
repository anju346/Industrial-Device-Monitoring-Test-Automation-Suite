#ifndef IDMS_UI_ALARM_STRIP_PANE_H_
#define IDMS_UI_ALARM_STRIP_PANE_H_

#include <afxcontrolbars.h>
#include <afxdockablepane.h>

#include <vector>

#include "idms/domain/Entities.h"
#include "idms/ui/UiTheme.h"

namespace idms {
namespace ui {

// Bottom-docked CDockablePane hosting an owner-data (virtual) CListCtrl for
// lag-free active alarm inspection with severity color coding.
class CAlarmStripPane : public CDockablePane {
public:
    CAlarmStripPane();
    ~CAlarmStripPane() override = default;

    void RefreshAlarms(const std::vector<idms::domain::Alarm>& alarms);

protected:
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnSize(UINT nType, int cx, int cy);
    afx_msg void OnPaint();
    afx_msg void OnGetDispInfo(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnListCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);

    DECLARE_MESSAGE_MAP()

private:
    CListCtrl list_;
    UiFonts fonts_;
    std::vector<idms::domain::Alarm> alarms_;
};

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_ALARM_STRIP_PANE_H_
