cmake_minimum_required(VERSION 3.21)
project(LoomDesktop VERSION 1.9.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT so loom-host.exe and loom-shell.exe run without external VCRedist DLLs.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    add_compile_options(/utf-8 /EHsc)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        add_compile_options(/Zi)
        add_link_options(/DEBUG:FULL /OPT:REF /OPT:ICF "/PDBALTPATH:%_PDB%")
    endif()
endif()

# One version for the code, the .exe resources, the installer and the updater.
set(LOOM_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(cmake/loom_version.h.in "${LOOM_GENERATED_DIR}/loom_version.h" @ONLY)
include_directories("${LOOM_GENERATED_DIR}")

# Verify fetched dependencies
set(MCU_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/material-color-utilities")
set(YOGA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/yoga")

if(NOT EXISTS "${MCU_DIR}/cpp/dynamiccolor/material_dynamic_colors.h")
    message(FATAL_ERROR "Missing third_party/material-color-utilities. Run: powershell -ExecutionPolicy Bypass -File tools/dev/fetch-deps.ps1")
endif()
if(NOT EXISTS "${YOGA_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "Missing third_party/yoga. Run: powershell -ExecutionPolicy Bypass -File tools/dev/fetch-deps.ps1")
endif()

# 1. Google material-color-utilities (Apache-2.0)
file(GLOB_RECURSE MCU_SOURCES CONFIGURE_DEPENDS "${MCU_DIR}/cpp/*.cc")
list(FILTER MCU_SOURCES EXCLUDE REGEX "_test\\.cc$")

add_library(loom_mcu STATIC ${MCU_SOURCES})
target_include_directories(loom_mcu
    PUBLIC  "${MCU_DIR}"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/compat"
)
target_compile_definitions(loom_mcu PRIVATE _USE_MATH_DEFINES)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(loom_mcu PRIVATE -Wno-everything /FIoptional)
elseif(MSVC)
    target_compile_options(loom_mcu PRIVATE /w /FIoptional)
endif()

# 2. Meta Yoga Flexbox (MIT)
# Yoga's top-level project fetches GoogleTest even when BUILD_TESTING is off.
add_subdirectory("${YOGA_DIR}/yoga" "${CMAKE_CURRENT_BINARY_DIR}/yoga/yoga" EXCLUDE_FROM_ALL)

# 3. loom_core (logging, minidumps, StateMailbox, WinRT safety)
add_library(loom_core STATIC
    libs/core/src/log.cpp
    libs/core/src/crash.cpp
    libs/core/src/json.cpp
    libs/core/src/calc.cpp
)
target_include_directories(loom_core PUBLIC libs/core/include)
target_compile_definitions(loom_core PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(loom_core PUBLIC user32 dbghelp)

# 4. loom_sys (monitors, DPI, WIC wallpaper + MCU seed extraction)
add_library(loom_sys STATIC
    libs/sys/src/appbar.cpp
    libs/sys/src/audio.cpp
    libs/sys/src/brightness.cpp
    libs/sys/src/app_catalog.cpp
    libs/sys/src/display.cpp
    libs/sys/src/foreground.cpp
    libs/sys/src/start_blocker.cpp
    libs/sys/src/tray_host.cpp
    libs/sys/src/power.cpp
    libs/sys/src/http.cpp
    libs/sys/src/image_decode.cpp
    libs/sys/src/bluetooth.cpp
    libs/sys/src/media.cpp
    libs/sys/src/network.cpp
    libs/sys/src/notifications.cpp
    libs/sys/src/radios.cpp
    libs/sys/src/secrets.cpp
    libs/sys/src/service_thread.cpp
    libs/sys/src/system_info.cpp
    libs/sys/src/taskbar.cpp
    libs/sys/src/vdesk.cpp
    libs/sys/src/window_tracker.cpp
    libs/sys/src/wifi.cpp
    libs/sys/src/window_utils.cpp
    libs/sys/src/wallpaper.cpp
    libs/sys/src/wallpaper_depth.cpp
    libs/sys/src/updater.cpp
)
target_include_directories(loom_sys PUBLIC libs/sys/include)
target_link_libraries(loom_sys PUBLIC
    loom_core loom_mcu
    user32 shell32 shcore windowscodecs ole32 oleaut32 dwmapi version propsys advapi32 winmm
    iphlpapi wlanapi pdh winhttp crypt32 bcrypt dxva2 wbemuuid powrprof
    windowsapp  # C++/WinRT (media sessions)
)

# 5. loom_m3e (DirectComposition + Direct2D 1.3 + DirectWrite + M3E springs/palette/widgets)
add_library(loom_m3e STATIC
    libs/m3e/src/tokens/palette.cpp
    libs/m3e/src/render/gpu.cpp
    libs/m3e/src/render/dcomp_window.cpp
    libs/m3e/src/render/painter.cpp
    libs/m3e/src/render/svg_path.cpp
    libs/m3e/src/text/type_engine.cpp
    libs/m3e/src/text/rich_text.cpp
    libs/m3e/src/widgets/text_field.cpp
    libs/m3e/src/widgets/primitives.cpp
)
target_include_directories(loom_m3e PUBLIC libs/m3e/include)
target_link_libraries(loom_m3e PUBLIC
    loom_core
    loom_mcu
    yogacore
    d3d11
    dxgi
    d2d1
    dwrite
    dcomp
    dwmapi
    user32
    gdi32
)

# 6. Applications
find_program(LOOM_RC_EXE NAMES rc.exe llvm-rc.exe)
function(loom_embed_rc target rc_rel)
    if(LOOM_RC_EXE)
        set(rc_in "${CMAKE_CURRENT_SOURCE_DIR}/${rc_rel}")
        set(res_out "${CMAKE_CURRENT_BINARY_DIR}/${target}.res")
        add_custom_command(
            OUTPUT "${res_out}"
            COMMAND "${LOOM_RC_EXE}" /nologo /I "${LOOM_GENERATED_DIR}" /fo "${res_out}" "${rc_in}"
            DEPENDS "${rc_in}" "${CMAKE_CURRENT_SOURCE_DIR}/apps/resources/loom.ico" "${LOOM_GENERATED_DIR}/loom_version.h"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/apps/resources"
            COMMENT "Compiling Win32 resources for ${target}"
            VERBATIM
        )
        set_source_files_properties("${res_out}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
        target_sources(${target} PRIVATE "${res_out}")
    endif()
endfunction()

add_executable(loom-shell WIN32
    apps/shell/src/main.cpp
    apps/shell/src/alt_tab.cpp
    apps/shell/src/corner_pill.cpp
    apps/shell/src/ii_bar.cpp
    apps/shell/src/dock.cpp
    apps/shell/src/edge_sliders.cpp
    apps/shell/src/gemini.cpp
    apps/shell/src/booru.cpp
    apps/shell/src/sidebar_left.cpp
    apps/shell/src/sidebar_right.cpp
    apps/shell/src/sidebar_right_quick.cpp
    apps/shell/src/launcher.cpp
    apps/shell/src/hotkeys.cpp
    apps/shell/src/start_menu.cpp
    apps/shell/src/start_content.cpp
    apps/shell/src/tray_popup.cpp
    apps/shell/src/lyrics.cpp
    apps/shell/src/widgets.cpp
    apps/shell/src/widget_draw.cpp
    apps/shell/src/stickers.cpp
    apps/shell/src/tones.cpp
    apps/shell/src/color_picker.cpp
    apps/shell/src/seasonal.cpp
    apps/shell/src/snow.cpp
    apps/shell/src/start_icons.cpp
    apps/shell/src/settings.cpp
    apps/shell/src/settings_window.cpp
    apps/shell/src/osd.cpp
    apps/shell/src/notification_toasts.cpp
    apps/shell/src/power_overlay.cpp
    apps/shell/src/quick_link_menu.cpp
    apps/shell/src/profiles.cpp
    apps/shell/src/profile_files.cpp
    apps/shell/src/presets.cpp
    apps/shell/src/welcome_wizard.cpp
    apps/shell/src/top_hub.cpp
    apps/shell/src/wallpaper_carousel.cpp
    apps/shell/src/window_fx.cpp
    apps/shell/src/update_manager.cpp
)
loom_embed_rc(loom-shell apps/resources/loom_shell.rc)
target_link_libraries(loom-shell PRIVATE loom_m3e loom_sys loom_core ole32 shcore secur32)

# Bundled fonts (fetched by tools/dev/fetch-deps.ps1) next to the executable.
set(LOOM_FONTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts")
if(EXISTS "${LOOM_FONTS_DIR}/GoogleSansFlex.ttf")
    add_custom_command(TARGET loom-shell POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:loom-shell>/assets/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${LOOM_FONTS_DIR}"
            "$<TARGET_FILE_DIR:loom-shell>/assets/fonts"
        VERBATIM)
else()
    message(WARNING "Bundled fonts missing: run tools/dev/fetch-deps.ps1 (the bar falls back to Segoe UI)")
endif()

add_executable(loom-host WIN32
    apps/host/src/main.cpp
)
loom_embed_rc(loom-host apps/resources/loom_host.rc)
target_link_libraries(loom-host PRIVATE loom_core loom_sys user32 ole32)

# 7. Unit tests (CTest)
enable_testing()

add_executable(loom_spring_test tests/spring_test.cpp)
target_link_libraries(loom_spring_test PRIVATE loom_m3e)
add_test(NAME loom_spring_test COMMAND loom_spring_test)

add_executable(loom_palette_test tests/palette_test.cpp)
target_link_libraries(loom_palette_test PRIVATE loom_m3e)
add_test(NAME loom_palette_test COMMAND loom_palette_test)

add_executable(loom_calc_test tests/calc_test.cpp)
target_link_libraries(loom_calc_test PRIVATE loom_core)
add_test(NAME loom_calc_test COMMAND loom_calc_test)

add_executable(loom_update_test tests/update_test.cpp)
target_link_libraries(loom_update_test PRIVATE loom_sys)
add_test(NAME loom_update_test COMMAND loom_update_test)

# These suites rely on assert even in the release preset used by CI.
target_compile_options(loom_spring_test PRIVATE /UNDEBUG)
target_compile_options(loom_palette_test PRIVATE /UNDEBUG)

add_executable(loom_alt_tab_hook_test tests/alt_tab_hook_test.cpp)
target_link_libraries(loom_alt_tab_hook_test PRIVATE loom_sys)
add_test(NAME loom_alt_tab_hook_test COMMAND loom_alt_tab_hook_test)

add_executable(loom_start_content_test tests/start_content_test.cpp apps/shell/src/start_content.cpp)
target_include_directories(loom_start_content_test PRIVATE apps/shell/src)
target_link_libraries(loom_start_content_test PRIVATE loom_sys)
target_compile_options(loom_start_content_test PRIVATE /UNDEBUG)
add_test(NAME loom_start_content_test COMMAND loom_start_content_test)

add_executable(loom_settings_test tests/settings_test.cpp apps/shell/src/settings.cpp apps/shell/src/profiles.cpp)
target_include_directories(loom_settings_test PRIVATE apps/shell/src)
target_link_libraries(loom_settings_test PRIVATE loom_sys loom_m3e)
add_test(NAME loom_settings_test COMMAND loom_settings_test)

add_executable(loom_services_test tests/services_test.cpp)
target_link_libraries(loom_services_test PRIVATE loom_sys)
add_test(NAME loom_services_test COMMAND loom_services_test)
set_tests_properties(loom_services_test PROPERTIES TIMEOUT 30)

add_executable(loom_depth_test tests/depth_test.cpp)
target_link_libraries(loom_depth_test PRIVATE loom_sys)
add_test(NAME loom_depth_test COMMAND loom_depth_test)

# Runs the real depth model (and can download it): manual, outside CI.
add_executable(loom_depth_smoke EXCLUDE_FROM_ALL tests/depth_smoke.cpp)
target_link_libraries(loom_depth_smoke PRIVATE loom_sys)

add_executable(loom_windows_services_smoke EXCLUDE_FROM_ALL tests/windows_services_smoke.cpp)
target_link_libraries(loom_windows_services_smoke PRIVATE loom_sys)

# Requires a Windows graphics session. Run explicitly, outside headless CI.
add_executable(loom_alt_tab_stress EXCLUDE_FROM_ALL tests/alt_tab_stress.cpp apps/shell/src/alt_tab.cpp)
target_include_directories(loom_alt_tab_stress PRIVATE apps/shell/src)
target_link_libraries(loom_alt_tab_stress PRIVATE loom_m3e loom_sys)
