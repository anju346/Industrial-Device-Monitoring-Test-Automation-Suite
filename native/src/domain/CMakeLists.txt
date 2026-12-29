set(IDMS_DOMAIN_HEADERS
    include/idms/domain/Entities.h
    include/idms/domain/DeviceStateMachine.h
    include/idms/domain/TestRunStateMachine.h
    include/idms/domain/IAlarmRuleStrategy.h
    include/idms/domain/IPollingStrategy.h
    include/idms/domain/ICommand.h
    include/idms/domain/DomainEvents.h
    include/idms/domain/IRepositories.h
    include/idms/domain/IDevicePorts.h
    include/idms/domain/IReportExportStrategy.h
)

set(IDMS_DOMAIN_SOURCES
    src/DeviceStateMachine.cpp
    src/TestRunStateMachine.cpp
    src/AlarmRuleStrategies.cpp
    src/EventBus.cpp
)

add_library(idms_domain STATIC
    ${IDMS_DOMAIN_HEADERS}
    ${IDMS_DOMAIN_SOURCES}
)

target_include_directories(idms_domain
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(idms_domain
    PUBLIC
        idms_core
)

idms_apply_compiler_settings(idms_domain)
set_target_properties(idms_domain PROPERTIES FOLDER "Domain")
