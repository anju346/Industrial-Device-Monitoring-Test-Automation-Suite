include(FetchContent)

# Google Test v1.12.1 is the last release officially supporting C++11.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/release-1.12.1.zip
)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

set(IDMS_CORE_TEST_SOURCES
    unit/core/CompatAndResultTests.cpp
    unit/core/BoundedBlockingQueueTests.cpp
    unit/core/ThreadPoolTests.cpp
    unit/core/AsyncLoggerTests.cpp
)

set(IDMS_DOMAIN_TEST_SOURCES
    unit/domain/DeviceStateMachineTests.cpp
    unit/domain/TestRunStateMachineTests.cpp
    unit/domain/AlarmRuleStrategyTests.cpp
    unit/domain/EventBusTests.cpp
)

set(IDMS_INFRA_TEST_SOURCES
    unit/infra/SqliteRepositoryTests.cpp
    unit/infra/ProtocolAndSimulatorTests.cpp
)

set(IDMS_APP_TEST_SOURCES
    unit/app/ApplicationServicesTests.cpp
    unit/app/TestEngineAndReportingTests.cpp
)

add_executable(idms_tests
    ${IDMS_CORE_TEST_SOURCES}
    ${IDMS_DOMAIN_TEST_SOURCES}
    ${IDMS_INFRA_TEST_SOURCES}
    ${IDMS_APP_TEST_SOURCES}
)

target_link_libraries(idms_tests
    PRIVATE
        idms_app
        idms_infra
        idms_domain
        idms_core
        GTest::gtest_main
)

idms_apply_compiler_settings(idms_tests)
set_target_properties(idms_tests PROPERTIES FOLDER "Tests")

gtest_discover_tests(idms_tests)
