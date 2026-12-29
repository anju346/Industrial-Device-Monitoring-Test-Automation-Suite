find_package(Threads REQUIRED)

set(IDMS_CORE_HEADERS
    include/idms/core/Compat.h
    include/idms/core/Error.h
    include/idms/core/PlatformHandles.h
    include/idms/core/TimeUtils.h
    include/idms/core/ILogger.h
    include/idms/core/AsyncLogger.h
    include/idms/core/BoundedBlockingQueue.h
    include/idms/core/ThreadPool.h
)

set(IDMS_CORE_SOURCES
    src/AsyncLogger.cpp
    src/ThreadPool.cpp
)

add_library(idms_core STATIC
    ${IDMS_CORE_HEADERS}
    ${IDMS_CORE_SOURCES}
)

target_include_directories(idms_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(idms_core
    PUBLIC
        Threads::Threads
)

idms_apply_compiler_settings(idms_core)
set_target_properties(idms_core PROPERTIES FOLDER "Core")
