include(FetchContent)

# ---------------------------------------------------------------------------
# Resolve SQLite3:
#   1) Prefer offline bundled amalgamation at native/third_party/sqlite3/
#   2) Otherwise try system / vcpkg SQLite3 package
#   3) Fallback to downloading official SQLite amalgamation via FetchContent
# ---------------------------------------------------------------------------
set(IDMS_SQLITE_BUNDLED_DIR "${CMAKE_SOURCE_DIR}/third_party/sqlite3")

if(EXISTS "${IDMS_SQLITE_BUNDLED_DIR}/sqlite3.c" AND EXISTS "${IDMS_SQLITE_BUNDLED_DIR}/sqlite3.h")
    message(STATUS "IDMS: Using bundled SQLite3 amalgamation from ${IDMS_SQLITE_BUNDLED_DIR}")
    add_library(idms_sqlite3 STATIC "${IDMS_SQLITE_BUNDLED_DIR}/sqlite3.c")
    target_include_directories(idms_sqlite3 PUBLIC "${IDMS_SQLITE_BUNDLED_DIR}")
    target_compile_definitions(idms_sqlite3 PUBLIC SQLITE_THREADSAFE=1 SQLITE_ENABLE_FTS5)
    add_library(SQLite::SQLite3 ALIAS idms_sqlite3)
else()
    find_package(SQLite3 QUIET)
    if(NOT SQLite3_FOUND)
        message(STATUS "IDMS: Fetching SQLite3 amalgamation (3.45.3)")
        FetchContent_Declare(
            sqlite3_amalgamation
            URL https://www.sqlite.org/2024/sqlite-amalgamation-3450300.zip
        )
        FetchContent_MakeAvailable(sqlite3_amalgamation)
        add_library(idms_sqlite3 STATIC "${sqlite3_amalgamation_SOURCE_DIR}/sqlite3.c")
        target_include_directories(idms_sqlite3 PUBLIC "${sqlite3_amalgamation_SOURCE_DIR}")
        target_compile_definitions(idms_sqlite3 PUBLIC SQLITE_THREADSAFE=1)
        add_library(SQLite::SQLite3 ALIAS idms_sqlite3)
    endif()
endif()

set(IDMS_INFRA_HEADERS
    include/idms/infra/sqlite/SqliteDb.h
    include/idms/infra/sqlite/SchemaMigrator.h
    include/idms/infra/sqlite/SqliteRepositories.h
    include/idms/infra/sqlite/TelemetryBatchWriter.h
    include/idms/infra/protocols/PollingStrategies.h
    include/idms/infra/protocols/WinsockTcpClient.h
    include/idms/infra/protocols/ProtocolStacks.h
    include/idms/infra/protocols/DeviceStackRegistry.h
    include/idms/infra/security/WindowsPasswordHasher.h
)

set(IDMS_INFRA_SOURCES
    src/sqlite/SqliteDb.cpp
    src/sqlite/SchemaMigrator.cpp
    src/sqlite/SqliteRepositories.cpp
    src/sqlite/TelemetryBatchWriter.cpp
    src/protocols/PollingStrategies.cpp
    src/protocols/WinsockTcpClient.cpp
    src/protocols/ProtocolStacks.cpp
    src/protocols/DeviceStackRegistry.cpp
    src/security/WindowsPasswordHasher.cpp
)

add_library(idms_infra STATIC
    ${IDMS_INFRA_HEADERS}
    ${IDMS_INFRA_SOURCES}
)

target_include_directories(idms_infra
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(idms_infra
    PUBLIC
        idms_domain
        idms_core
        SQLite::SQLite3
        ws2_32
        bcrypt
)

idms_apply_compiler_settings(idms_infra)
set_target_properties(idms_infra PROPERTIES FOLDER "Infrastructure")
