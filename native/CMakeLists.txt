cmake_minimum_required(VERSION 3.20)

project(IndustrialDeviceMonitor
    VERSION 0.1.0
    DESCRIPTION "Industrial Device Monitoring & Test Automation Suite (C++11 / MFC / Win32 / SQLite)"
    LANGUAGES C CXX
)

# ---------------------------------------------------------------------------
# Strict C++11 standard enforcement (no compiler extensions, no C++14/17 drift)
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json for static analysis / IDE tooling
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Organize Visual Studio solution explorer folders cleanly
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# ---------------------------------------------------------------------------
# Platform enforcement: native Windows desktop target only
# ---------------------------------------------------------------------------
if(NOT WIN32)
    message(FATAL_ERROR "Industrial Device Monitoring & Test Automation Suite is a native Windows-only application (Visual Studio + MSVC + Win32 + MFC).")
endif()

# ---------------------------------------------------------------------------
# Build options
# ---------------------------------------------------------------------------
option(IDMS_BUILD_UI "Build native Windows MFC desktop application" ON)
option(IDMS_BUILD_TESTS "Build Google Test unit test suite" ON)
option(IDMS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# ---------------------------------------------------------------------------
# Shared compiler settings
# ---------------------------------------------------------------------------
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CompilerSettings.cmake")

# ---------------------------------------------------------------------------
# Layered targets
# ---------------------------------------------------------------------------
add_subdirectory(src/core)
add_subdirectory(src/domain)
add_subdirectory(src/infrastructure)
add_subdirectory(src/application)

if(IDMS_BUILD_UI)
    add_subdirectory(src/ui)
endif()

# ---------------------------------------------------------------------------
# Unit tests (Google Test v1.12.1 — last release officially supporting C++11)
# ---------------------------------------------------------------------------
if(IDMS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
