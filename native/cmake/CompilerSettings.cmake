# Shared compiler and platform flags for all IDMS targets.

function(idms_apply_compiler_settings target_name)
    if(NOT MSVC)
        message(FATAL_ERROR "IDMS requires MSVC (Visual Studio 2019/2022) on Windows.")
    endif()

    target_compile_options(${target_name} PRIVATE
        /W4
        /permissive-
        /utf-8
        /EHsc
        /MP
    )
    if(IDMS_WARNINGS_AS_ERRORS)
        target_compile_options(${target_name} PRIVATE /WX)
    endif()
    target_compile_definitions(${target_name} PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
        _WIN32_WINNT=0x0601   # Target Windows 7+ for SRWLOCK and CNG APIs
    )
endfunction()
