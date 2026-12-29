set(IDMS_UI_HEADERS
    include/idms/ui/Resource.h
    include/idms/ui/StringConvert.h
    include/idms/ui/UiTheme.h
    include/idms/ui/UiPostMessageBridge.h
    include/idms/ui/AppBootstrap.h
    include/idms/ui/LoginDlg.h
    include/idms/ui/DeviceExplorerPane.h
    include/idms/ui/AlarmStripPane.h
    include/idms/ui/LiveChartCtrl.h
    include/idms/ui/DashboardView.h
    include/idms/ui/DevicesView.h
    include/idms/ui/MonitorView.h
    include/idms/ui/AlarmsView.h
    include/idms/ui/LogsView.h
    include/idms/ui/TestRunnerView.h
    include/idms/ui/ReportsView.h
    include/idms/ui/ConfigAndAdminView.h
    include/idms/ui/MainFrm.h
    include/idms/ui/IdmsApp.h
)

set(IDMS_UI_SOURCES
    src/UiPostMessageBridge.cpp
    src/AppBootstrap.cpp
    src/LoginDlg.cpp
    src/DeviceExplorerPane.cpp
    src/AlarmStripPane.cpp
    src/LiveChartCtrl.cpp
    src/DashboardView.cpp
    src/DevicesView.cpp
    src/MonitorView.cpp
    src/AlarmsView.cpp
    src/LogsView.cpp
    src/TestRunnerView.cpp
    src/ReportsView.cpp
    src/ConfigAndAdminView.cpp
    src/MainFrm.cpp
    src/IdmsApp.cpp
)

# Use MFC in a shared DLL (standard for Feature Pack CFrameWndEx / CDockablePane).
set(CMAKE_MFC_FLAG 2)

add_executable(IDMS_Desktop WIN32
    ${IDMS_UI_HEADERS}
    ${IDMS_UI_SOURCES}
    app.manifest
)

target_include_directories(IDMS_Desktop
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_definitions(IDMS_Desktop
    PRIVATE
        _AFXDLL
        _WINDOWS
)

target_link_libraries(IDMS_Desktop
    PRIVATE
        idms_app
        idms_infra
        idms_domain
        idms_core
        gdiplus
        comctl32
        uxtheme
        shell32
        ole32
)

idms_apply_compiler_settings(IDMS_Desktop)
set_target_properties(IDMS_Desktop PROPERTIES
    FOLDER "UI"
    OUTPUT_NAME "IndustrialDeviceMonitor"
)
