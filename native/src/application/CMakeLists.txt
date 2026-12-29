set(IDMS_APP_HEADERS
    include/idms/app/AuditTrailService.h
    include/idms/app/AuthService.h
    include/idms/app/ConfigurationService.h
    include/idms/app/AlarmEvaluationService.h
    include/idms/app/DeviceManagementService.h
    include/idms/app/MonitoringOrchestrator.h
    include/idms/app/SimpleJsonParams.h
    include/idms/app/TestStepCommands.h
    include/idms/app/TestExecutionEngine.h
    include/idms/app/ReportExportStrategies.h
    include/idms/app/ReportingService.h
)

set(IDMS_APP_SOURCES
    src/AuditTrailService.cpp
    src/AuthService.cpp
    src/ConfigurationService.cpp
    src/AlarmEvaluationService.cpp
    src/DeviceManagementService.cpp
    src/MonitoringOrchestrator.cpp
    src/TestStepCommands.cpp
    src/TestExecutionEngine.cpp
    src/ReportExportStrategies.cpp
    src/ReportingService.cpp
)

add_library(idms_app STATIC
    ${IDMS_APP_HEADERS}
    ${IDMS_APP_SOURCES}
)

target_include_directories(idms_app
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(idms_app
    PUBLIC
        idms_infra
        idms_domain
        idms_core
)

idms_apply_compiler_settings(idms_app)
set_target_properties(idms_app PROPERTIES FOLDER "Application")
