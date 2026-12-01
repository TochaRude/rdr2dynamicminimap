cmake_minimum_required(VERSION 3.20)
project(DynamicMinimap LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

# Core platform-independent library (config + dynamic minimap state machine)
add_library(dynamic_minimap_core STATIC
    src/Config.cpp
    src/DynamicLogic.cpp
)
target_include_directories(dynamic_minimap_core PUBLIC src)

if(MSVC)
    target_compile_options(dynamic_minimap_core PRIVATE /W4 /WX /EHsc /utf-8 /Brepro)
elseif(MINGW)
    target_compile_options(dynamic_minimap_core PRIVATE
        -Wall -Wextra -Werror
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=."
    )
endif()

# Unit test executable
add_executable(dynamic_minimap_tests
    tests/test_logic.cpp
)
target_link_libraries(dynamic_minimap_tests PRIVATE dynamic_minimap_core)
if(MSVC)
    target_compile_options(dynamic_minimap_tests PRIVATE /W4 /WX /EHsc /utf-8 /Brepro)
elseif(MINGW)
    target_compile_options(dynamic_minimap_tests PRIVATE
        -Wall -Wextra -Werror
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=."
    )
    target_link_options(dynamic_minimap_tests PRIVATE -static -static-libgcc -static-libstdc++ -Wl,--gc-sections)
endif()
add_test(NAME DynamicMinimapUnitTests COMMAND dynamic_minimap_tests)

# Build the RDR2 .asi plugin on Windows x64 (MSVC or MinGW-w64)
if(WIN32 AND (MSVC OR MINGW))
    if(MSVC)
        set(SH_DEF_FILE "${CMAKE_CURRENT_SOURCE_DIR}/sdk/ScriptHookRDR2.def")
        set(SH_IMPORT_LIB "${CMAKE_CURRENT_BINARY_DIR}/ScriptHookRDR2.lib")
        add_custom_command(
            OUTPUT "${SH_IMPORT_LIB}"
            COMMAND lib.exe /nologo "/DEF:${SH_DEF_FILE}" "/OUT:${SH_IMPORT_LIB}" /MACHINE:X64
            DEPENDS "${SH_DEF_FILE}"
            COMMENT "Generating ScriptHookRDR2.lib import library from ScriptHookRDR2.def"
            VERBATIM
        )
    else()
        find_program(DLLTOOL_EXECUTABLE NAMES x86_64-w64-mingw32-dlltool dlltool REQUIRED)
        set(SH_DEF_FILE "${CMAKE_CURRENT_SOURCE_DIR}/sdk/ScriptHookRDR2_mingw.def")
        set(SH_IMPORT_LIB "${CMAKE_CURRENT_BINARY_DIR}/libScriptHookRDR2.a")
        add_custom_command(
            OUTPUT "${SH_IMPORT_LIB}"
            COMMAND "${DLLTOOL_EXECUTABLE}" --deterministic-libraries -d "${SH_DEF_FILE}" -l "${SH_IMPORT_LIB}"
            DEPENDS "${SH_DEF_FILE}"
            COMMENT "Generating libScriptHookRDR2.a import library from ScriptHookRDR2_mingw.def"
            VERBATIM
        )
    endif()

    add_custom_target(ScriptHookRDR2_ImportLib DEPENDS "${SH_IMPORT_LIB}")

    add_library(DynamicMinimap SHARED
        src/dllmain.cpp
        src/Script.cpp
    )
    add_dependencies(DynamicMinimap ScriptHookRDR2_ImportLib)
    target_include_directories(DynamicMinimap PRIVATE src sdk)
    target_link_libraries(DynamicMinimap PRIVATE dynamic_minimap_core "${SH_IMPORT_LIB}")

    set_target_properties(DynamicMinimap PROPERTIES
        OUTPUT_NAME "DynamicMinimap"
        PREFIX ""
        SUFFIX ".asi"
    )

    target_compile_definitions(DynamicMinimap PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )

    if(MSVC)
        target_compile_options(DynamicMinimap PRIVATE /W4 /WX /EHsc /utf-8 /Brepro)
        target_link_options(DynamicMinimap PRIVATE
            $<$<CONFIG:Release>:/DEBUG:NONE>
            $<$<CONFIG:Release>:/Brepro>
        )
    else()
        target_compile_options(DynamicMinimap PRIVATE
            -Wall -Wextra -Werror
            "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=."
        )
        target_link_options(DynamicMinimap PRIVATE
            -static
            -static-libgcc
            -static-libstdc++
            -Wl,--gc-sections
            $<$<CONFIG:Release>:-s>
        )
    endif()
endif()
