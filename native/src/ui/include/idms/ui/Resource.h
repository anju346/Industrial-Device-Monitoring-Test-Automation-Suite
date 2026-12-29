#ifndef IDMS_UI_RESOURCE_H_
#define IDMS_UI_RESOURCE_H_

// Win32 / MFC Custom Application Messages
#define WM_APP_DOMAIN_EVENT         (WM_APP + 101)
#define WM_APP_REFRESH_STATUS       (WM_APP + 102)

// Main Frame & Menu / Toolbar Command IDs
#define ID_CMD_POLL_START           32771
#define ID_CMD_POLL_STOP            32772
#define ID_CMD_RUN_TEST             32773
#define ID_CMD_ACK_ALL              32774
#define ID_CMD_EXPORT_CSV           32775
#define ID_CMD_FAULT_INJECT         32776
#define ID_CMD_SWITCH_USER          32777
#define ID_CMD_EXIT                 32778
#define ID_CMD_CONNECT_ALL          32779
#define ID_CMD_DISCONNECT_ALL       32780
#define ID_CMD_VIEW_DASHBOARD       32781
#define ID_CMD_VIEW_DEVICES         32782
#define ID_CMD_VIEW_MONITOR         32783
#define ID_CMD_VIEW_TESTS           32784
#define ID_CMD_VIEW_LOGS            32785
#define ID_CMD_VIEW_REPORTS         32786
#define ID_CMD_VIEW_CONFIG          32787
#define ID_CMD_ABOUT                32788
#define ID_CMD_VIEW_ALARMS          32789

// Dockable Pane & Child Control IDs
#define ID_PANE_DEVICE_EXPLORER     40001
#define ID_PANE_ALARM_STRIP         40002
#define ID_CTRL_MAIN_TABS           40010
#define ID_CTRL_DEVICE_TREE         40011
#define ID_CTRL_ALARM_LIST          40012
#define ID_CTRL_TOOLBAR             40013
#define ID_CTRL_STATUSBAR           40014
#define ID_VIEW_DASHBOARD           41001
#define ID_VIEW_DEVICES             41002
#define ID_VIEW_MONITOR             41003
#define ID_VIEW_ALARMS              41004
#define ID_VIEW_LOGS                41005
#define ID_VIEW_TESTS               41006
#define ID_VIEW_REPORTS             41007
#define ID_VIEW_CONFIG              41008
#define ID_TIMER_UI_TICK            50001
#define ID_TIMER_CHART_TICK         50002

#endif  // IDMS_UI_RESOURCE_H_
