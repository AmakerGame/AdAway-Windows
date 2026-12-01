cmake_minimum_required(VERSION 3.20)
project(AdAwayWindows C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_executable(AdAwayWindows WIN32
    main.c
    settings.c
    blocklist.c
    hosts_file.c
    ui.c
    resources.rc
)

target_compile_definitions(AdAwayWindows PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0601)
target_compile_options(AdAwayWindows PRIVATE /W4 /utf-8)
target_link_libraries(AdAwayWindows PRIVATE wininet shell32 shlwapi comctl32 ws2_32)
if(MSVC)
    target_link_options(AdAwayWindows PRIVATE "/MANIFEST:EMBED" "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/app.manifest" "/MANIFESTUAC:level='requireAdministrator'")
endif()
set_target_properties(AdAwayWindows PROPERTIES OUTPUT_NAME "AdAway-Windows")
