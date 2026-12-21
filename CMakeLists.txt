cmake_minimum_required(VERSION 3.16)

# ----------------------------------------------------------------------------
# Header dependency scanning for Makefile generators.
# Do NOT use cl.exe's /showIncludes here: on a non-English Windows the prefix is
# localized and emitted as UTF-8, while CMake writes the NMake makefiles in the
# ANSI code page - the filter never matches, .obj.d files stay empty, and header
# edits silently leave stale objects behind. CMake's own include scanner is
# encoding-independent (project lesson, 2026-10-24).
# ----------------------------------------------------------------------------
if(CMAKE_GENERATOR MATCHES "Makefiles")
    set(CMAKE_DEPENDS_USE_COMPILER FALSE)
endif()

project(AHKDeck VERSION 0.9.0 LANGUAGES C CXX RC)

# Static CRT (/MT): the shipped exe must run with ZERO VC++ redistributable
# dependencies ("单 exe 即装即用"). CMP0091 NEW lets CMAKE_MSVC_RUNTIME_LIBRARY
# control the flag instead of hardcoded /MD; do NOT re-add /MD to
# add_compile_options - the two fight. Third-party libs linked into the exe
# (FLTK at the UI milestone) must be built with the same flag (4_build passes
# -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded to the FLTK configure).
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ----------------------------------------------------------------------------
# Supported target is strictly Windows x64 (64-bit), Win10/11.
# The engine spawns the official AutoHotkey interpreter as a child process
# (MSVC/Win32 only, m192); there is no 32-bit or cross-platform story. Fail the
# configure loudly instead of shipping a silent 32-bit build.
# ----------------------------------------------------------------------------
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR
        "AHKDeck supports only Windows x64 (64-bit). "
        "Configure with a 64-bit toolchain. "
        "Current pointer size: ${CMAKE_SIZEOF_VOID_P} bytes.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ----------------------------------------------------------------------------
# Output policy (project AGENTS.md):
#   * the shipped exe goes to <project>/.build - and only there;
#   * every intermediate (build tree, test binaries) lives in <project>/.temp.
# The CMake build tree itself is .temp/cmake_build (see tools/build/4_build.bat).
# ----------------------------------------------------------------------------
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/../.build")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_SOURCE_DIR}/../.build")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_SOURCE_DIR}/../.build")
set(AHKDECK_TEMP_BIN "${CMAKE_SOURCE_DIR}/../.temp/bin")

# MSVC: UTF-8 sources (Chinese comments are fine with this flag - without it
# MSVC parses them as GBK and a trailing byte can swallow the next #include),
# strict conformance, conformant preprocessor. CRT staticness is handled by
# CMAKE_MSVC_RUNTIME_LIBRARY above - never re-add /MD or /MT here.
# /W4 is opt-in per target, never global: third-party targets keep their own
# warning level and a global /W4 would print one D9025 per file.
if(MSVC)
    add_compile_options(/utf-8 /permissive- /Zc:preprocessor)
endif()

# ----------------------------------------------------------------------------
# core - pure logic layer. Must stay free of FLTK, windows.h GUI calls and the
# engine; this is what keeps it unit-testable (see docs/maintainer/目录结构说明.md).
# ----------------------------------------------------------------------------
add_library(core STATIC
    src/core/Version.cpp
    src/core/AppPaths.cpp
    src/core/TextFile.cpp
    src/core/HelpIndex.cpp
    src/core/LaunchPolicy.cpp
    src/core/RunHistory.cpp
    src/core/ProcProbe.cpp
    src/core/Settings.cpp
    src/core/Hotkeys.cpp
    src/core/Json.cpp
    src/core/AiPolicy.cpp
    src/core/ValidatePreflight.cpp
    src/core/Updater.cpp
    src/core/ScriptCatalog.cpp
    src/core/ScriptGroups.cpp
    src/core/MarkdownLite.cpp
    src/core/ScriptHeader.cpp
    src/core/ExeCompiler.cpp
    src/core/ResourceStats.cpp
    src/core/Housekeeping.cpp
    src/core/ZipPackage.cpp
    src/core/Elevation.cpp
    src/core/Workspaces.cpp
)
# m212: ZipPackage validates the archive from its central directory with plain
# C++ and extracts through the system Shell zip namespace (the Explorer code,
# present on every supported Win10/11) - no zip library is vendored, so the
# reader API stays out of every other module and the exe stays small. The
# namespace needs ole32/oleaut32 for the COM dispatch.
target_include_directories(core PUBLIC "${CMAKE_SOURCE_DIR}/src")
# m094: the version has exactly ONE source - project(AHKDeck VERSION ...) above.
# src/core/Version.h derives its constants from these macros and VersionString()
# builds the text from them, so a bump is a one-line edit and the .rc follows
# automatically. test_version.cpp no longer hardcodes the number.
target_compile_definitions(core PUBLIC
    AHKDECK_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    AHKDECK_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    AHKDECK_VERSION_PATCH=${PROJECT_VERSION_PATCH})
# m092: the updater speaks WinHTTP. That is networking, not GUI - core still
# has no window toolkit dependency, so the unit tests link it unchanged.
# m107: ResourceStats reads process counters (psapi) and the GPU counter (PDH).
# Measurement again, not GUI: core's no-window-toolkit rule still holds.
target_link_libraries(core PUBLIC winhttp psapi pdh ole32 oleaut32)
if(MSVC)
    target_compile_options(core PRIVATE /W4 /WX)
endif()

# ----------------------------------------------------------------------------
# engine - out-of-process host layer (m192, replaces the m010 AutoHotkey_H DLL).
# Spawns one patched official kernel EXE per session (error/menu JSON bridges,
# NO_TRAY, Job Object). Nothing is linked or loaded into this process - the one
# shipped kernel file simply sits next to AHKDeck.exe.
# ----------------------------------------------------------------------------
add_library(engine STATIC
    src/engine/DeckEngine.cpp
)
target_link_libraries(engine PUBLIC core user32)
if(MSVC)
    target_compile_options(engine PRIVATE /W4 /WX)
endif()

# ----------------------------------------------------------------------------
# agent - the script tools and the MCP endpoint (m063/m064). Depends on core and
# engine only: no FLTK, no HTTP. Everything that drives a tool - the MCP stdio
# server here, and the gate that calls tools without any model - shares this one
# implementation, so the tool list cannot fork into a second truth.
#
# The built-in conversation loop (ai/, m018) is gone: m065 handed the model and
# the retry policy to external agents, which do that better than our 8-step
# loop ever did.
# ----------------------------------------------------------------------------
add_library(agent STATIC
    src/agent/Toolbox.cpp
    src/agent/McpServer.cpp
)
target_link_libraries(agent PUBLIC core engine)
if(MSVC)
    target_compile_options(agent PRIVATE /W4 /WX)
endif()

# ----------------------------------------------------------------------------
# ui - FLTK-based interface layer (m014).
# The FLTK static library is built by tools/build/4_build.bat from .3rd/fltk-1.4.5
# with /MT, so it links into the single shipped exe (no DLL next to it beyond
# the kernel). The build tree lives in .temp per AGENTS.md rule 8.
# ----------------------------------------------------------------------------
set(AHKDECK_FLTK_BUILD "${CMAKE_SOURCE_DIR}/../.temp/fltk-build")
if(NOT EXISTS "${AHKDECK_FLTK_BUILD}/FLTKConfig.cmake")
    message(FATAL_ERROR
        "FLTK build tree missing at .temp/fltk-build. "
        "Run tools/build/4_build.bat first - it configures and builds FLTK before AHKDeck.")
endif()
list(APPEND CMAKE_PREFIX_PATH "${AHKDECK_FLTK_BUILD}")
find_package(FLTK 1.4 REQUIRED NO_MODULE)

add_library(deckui STATIC
    src/ui/Theme.cpp
    src/ui/NativeHooks.cpp
    src/ui/DeckUI.cpp
    src/ui/DeckTitleBar.cpp
    src/ui/DeckFrame.cpp
    src/ui/DeckDialog.cpp
    src/ui/AboutDialog.cpp
    src/ui/MarkdownView.cpp
    src/ui/UpdateDialog.cpp
    src/ui/ScriptDownloadDialog.cpp
    src/ui/SubscribeDialog.cpp
    src/ui/ScriptInfoDialog.cpp
    src/ui/OptionsDialog.cpp
    src/ui/SourceChoice.cpp
    src/ui/WindowFrame.cpp
    src/ui/WindowShadow.cpp
    src/ui/ImeInPlace.cpp
    src/ui/FltkErrorChannel.cpp
)
# Theme.cpp defines g_popupCheckColor / g_borderColour, the two globals the
# patched FLTK sources read but never define (tools/patches/fltk-1.4.5).
target_include_directories(deckui SYSTEM PUBLIC ${FLTK_INCLUDE_DIRS})
target_link_libraries(deckui PUBLIC engine agent fltk::fltk fltk::images
    comctl32 ole32 shell32 gdi32 dwmapi user32 version imm32)
if(MSVC)
    target_compile_options(deckui PRIVATE /W4 /WX)
endif()

# ----------------------------------------------------------------------------
# Product executable. GUI subsystem: double-clicking AHKDeck.exe must NOT open a
# console window (rules-standing.md 13), so it links with /SUBSYSTEM:WINDOWS.
# The entry stays the CRT's main() flavour (/ENTRY:mainCRTStartup) because every
# code path here is written against main(); the CLI paths re-attach to the parent
# console at runtime instead of getting one from the subsystem.
# ----------------------------------------------------------------------------
add_executable(AHKDeck WIN32
    src/main.cpp
)
target_link_libraries(AHKDeck PRIVATE core engine deckui)
if(MSVC)
    target_compile_options(AHKDeck PRIVATE /W4 /WX)
    target_link_options(AHKDeck PRIVATE /ENTRY:mainCRTStartup)
endif()

# Windows VERSIONINFO (explorer "file version" fields). The template is
# configured from project(VERSION) so a version bump touches CMakeLists.txt +
# src/core/Version.h only; the generated .rc is an intermediate under .temp.
configure_file("${CMAKE_SOURCE_DIR}/tools/build/version_info.rc.in"
               "${CMAKE_BINARY_DIR}/version_info.rc" @ONLY)
# The .rc references these two by bare name; copy them next to the generated
# .rc so rc.exe never needs an absolute source path.
configure_file("${CMAKE_SOURCE_DIR}/src/ui/DeckIcon.h"
               "${CMAKE_BINARY_DIR}/DeckIcon.h" COPYONLY)
configure_file("${CMAKE_SOURCE_DIR}/assets/image/autohotkey.ico"
               "${CMAKE_BINARY_DIR}/autohotkey.ico" COPYONLY)
configure_file("${CMAKE_SOURCE_DIR}/assets/image/WeChatPay.svg"
               "${CMAKE_BINARY_DIR}/WeChatPay.svg" COPYONLY)
configure_file("${CMAKE_SOURCE_DIR}/assets/image/ALiPay.svg"
               "${CMAKE_BINARY_DIR}/ALiPay.svg" COPYONLY)
target_sources(AHKDeck PRIVATE "${CMAKE_BINARY_DIR}/version_info.rc")

# m097/m098: docs\ (the MCP access doc) ships next to the exe. Copying it as
# part of the build keeps the .build folder - and therefore the release zip -
# identical to what 帮助 > MCP 接入 opens, with no second place to update.
# The same rule applies to licenses\: the upstream license texts are part of the
# distributed product (GPL-2.0 requires the copy to travel with the program).
# m119: LICENSE and THIRD-PARTY-NOTICES.md are part of the distribution as well,
# so the .build folder is already the complete release whitelist (see
# tools/build/打包清单.md); the packaging step only copies, never invents files.
#
# m224: staging is an always-run target, not AHKDeck's POST_BUILD. A docs-only
# or catalog-only change never relinks the exe, so POST_BUILD did not fire and
# 6_package.ps1 zipped whatever stale copy .build already had (hit twice in the
# 0.4.x cycle). Every command below is idempotent (copy_if_different /
# copy_directory), so running them on each build costs milliseconds.
set(AHKDECK_SCRIPT_CATALOG "${CMAKE_SOURCE_DIR}/../.ahk-v2-scripts/scripts.json")
set(AHKDECK_KERNEL_OFFICIAL "${CMAKE_SOURCE_DIR}/../.temp/kernel_official/AutoHotkey64.exe")

# m146: the downloader is local-first, so a catalog copy must ship with the exe.
# The script repository is the single source of truth; the build only copies it,
# never invents or edits it. Missing repo (a standalone .main checkout) simply
# leaves the dialog asking for a manual 刷新.
#
# m192 P4: exactly ONE interpreter PE ships next to AHKDeck.exe. The engine
# spawns <exeDir>\AutoHotkey64.exe once per session (NO_TRAY + JSON error/menu
# bridges), and src/core/ExeCompiler.cpp bundles every compiled script into a copy
# of that very image - the editor and the compiled exe are the same interpreter.
# The old m172/m190 layout staged a second AutoHotkey64.exe under tools\ for the
# compiler and an AutoHotkey64.dll for the in-process kernel; both were retired
# with the m192 single-kernel plan. Same discipline as the script catalog: the
# build only copies, never invents. A standalone .main checkout without
# .temp\kernel_official simply leaves the deck reporting a missing kernel at run
# time, and the shipping gate fails the package closed.
# The staging destination is spelled out instead of $<TARGET_FILE_DIR:AHKDeck>:
# that generator expression makes this target depend on the exe, which would
# close a cycle with the dependency below. RUNTIME_OUTPUT_DIRECTORY is .build
# for every config (see the top of this file).
set(AHKDECK_STAGE_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
set(AHKDECK_STAGE_COMMANDS
    # copy_directory never deletes, so a doc removed from docs\ would linger in
    # .build\docs and keep shipping. Wipe the shipped set, then re-copy it.
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${AHKDECK_STAGE_DIR}/docs"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${AHKDECK_STAGE_DIR}/docs"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/docs" "${AHKDECK_STAGE_DIR}/docs"
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${AHKDECK_STAGE_DIR}/docs/maintainer"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets/licenses" "${AHKDECK_STAGE_DIR}/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/LICENSE" "${AHKDECK_STAGE_DIR}/LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/THIRD-PARTY-NOTICES.md" "${AHKDECK_STAGE_DIR}/THIRD-PARTY-NOTICES.md")
if(EXISTS "${AHKDECK_SCRIPT_CATALOG}")
    list(APPEND AHKDECK_STAGE_COMMANDS
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${AHKDECK_SCRIPT_CATALOG}" "${AHKDECK_STAGE_DIR}/docs/scripts.json")
endif()
if(EXISTS "${AHKDECK_KERNEL_OFFICIAL}")
    list(APPEND AHKDECK_STAGE_COMMANDS
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${AHKDECK_KERNEL_OFFICIAL}"
                "${AHKDECK_STAGE_DIR}/AutoHotkey64.exe")
endif()
add_custom_target(AHKDeckStage ALL ${AHKDECK_STAGE_COMMANDS}
    COMMENT "Staging docs, licenses, notices, catalog and kernel next to AHKDeck.exe")
add_dependencies(AHKDeck AHKDeckStage)

# ----------------------------------------------------------------------------
# Tests (ctest gate - tools/build/5_test.bat fails on any failing test).
# Test binaries are intermediates: they go to .temp/bin, never .build.
# ----------------------------------------------------------------------------
enable_testing()

add_executable(test_version
    test/test_version.cpp
)
target_link_libraries(test_version PRIVATE core)
if(MSVC)
    target_compile_options(test_version PRIVATE /W4 /WX)
endif()
set_target_properties(test_version PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME version COMMAND test_version)

# m015: the editor's disk codec (UTF-8/BOM/UTF-16LE + line endings). Pure
# logic, so it lives in core and runs without FLTK or the kernel.
set(AHKDECK_TEXTFILE_DIR "${CMAKE_SOURCE_DIR}/../.temp/textfile_gate")
file(MAKE_DIRECTORY "${AHKDECK_TEXTFILE_DIR}")
add_executable(test_textfile
    test/test_textfile.cpp
)
target_link_libraries(test_textfile PRIVATE core)
if(MSVC)
    target_compile_options(test_textfile PRIVATE /W4 /WX)
endif()
set_target_properties(test_textfile PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME textfile COMMAND test_textfile)
set_tests_properties(textfile PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_TEXTFILE_DIR}")

# m243/obj02-F1: the official-signature index (pure logic).
add_executable(test_helpindex
    test/test_helpindex.cpp
)
target_link_libraries(test_helpindex PRIVATE core)
if(MSVC)
    target_compile_options(test_helpindex PRIVATE /W4 /WX)
endif()
set_target_properties(test_helpindex PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME helpindex COMMAND test_helpindex)

# m243/obj08: launch-policy pure logic (/force, job flags, UI restrictions).
add_executable(test_launchpolicy
    test/test_launchpolicy.cpp
)
target_link_libraries(test_launchpolicy PRIVATE core)
if(MSVC)
    target_compile_options(test_launchpolicy PRIVATE /W4 /WX)
endif()
set_target_properties(test_launchpolicy PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME launchpolicy COMMAND test_launchpolicy)

# m244/direction B: run-history receipts (pure Json + Win32 file IO).
add_executable(test_runhistory
    test/test_runhistory.cpp
)
target_link_libraries(test_runhistory PRIVATE core)
if(MSVC)
    target_compile_options(test_runhistory PRIVATE /W4 /WX)
endif()
set_target_properties(test_runhistory PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME runhistory COMMAND test_runhistory)

# m244/direction A: stateless process probe (read-only Win32 measurement).
add_executable(test_procprobe
    test/test_procprobe.cpp
)
target_link_libraries(test_procprobe PRIVATE core)
if(MSVC)
    target_compile_options(test_procprobe PRIVATE /W4 /WX)
endif()
set_target_properties(test_procprobe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME procprobe COMMAND test_procprobe)

# m017: window geometry persistence (hand-editable ui.ini).
set(AHKDECK_SETTINGS_DIR "${CMAKE_SOURCE_DIR}/../.temp/settings_gate")
file(MAKE_DIRECTORY "${AHKDECK_SETTINGS_DIR}")
add_executable(test_settings
    test/test_settings.cpp
)
target_link_libraries(test_settings PRIVATE core)
if(MSVC)
    target_compile_options(test_settings PRIVATE /W4 /WX)
endif()
set_target_properties(test_settings PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME settings COMMAND test_settings)
set_tests_properties(settings PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_SETTINGS_DIR}")

# m023: the AHK hotkey grammar -> Win32 modifiers/VK, and the per-script binding
# file. Pure logic: no window, no kernel, so the table itself is the unit under
# test.
set(AHKDECK_HOTKEY_DIR "${CMAKE_SOURCE_DIR}/../.temp/hotkey_gate")
file(MAKE_DIRECTORY "${AHKDECK_HOTKEY_DIR}")
add_executable(test_hotkeys
    test/test_hotkeys.cpp
)
target_link_libraries(test_hotkeys PRIVATE core)
if(MSVC)
    target_compile_options(test_hotkeys PRIVATE /W4 /WX)
endif()
set_target_properties(test_hotkeys PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME hotkeys COMMAND test_hotkeys)
set_tests_properties(hotkeys PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_HOTKEY_DIR}")

# m107: the status bar's resource numbers. The CPU percentage is pure arithmetic
# (two GetProcessTimes readings + the wall clock), so it is unit-tested without
# a process or a GPU; the Win32 sampling itself is proved by the stats gate
# against the shipped exe.
add_executable(test_resources
    test/test_resources.cpp
)
target_link_libraries(test_resources PRIVATE core)
if(MSVC)
    target_compile_options(test_resources PRIVATE /W4 /WX)
endif()
set_target_properties(test_resources PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME resources COMMAND test_resources)

# m109: the startup cleanup. The JSON knob and the day arithmetic are pure; the
# delete pass runs on a throwaway directory under %TEMP%, and the shipped-exe
# gate proves the deck actually calls it at startup.
add_executable(test_housekeeping
    test/test_housekeeping.cpp
)
target_link_libraries(test_housekeeping PRIVATE core)
if(MSVC)
    target_compile_options(test_housekeeping PRIVATE /W4 /WX)
endif()
set_target_properties(test_housekeeping PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME housekeeping COMMAND test_housekeeping)

# m018: JSON + the AI's file boundary.
add_executable(test_json
    test/test_json.cpp
)
target_link_libraries(test_json PRIVATE core)
if(MSVC)
    target_compile_options(test_json PRIVATE /W4 /WX)
endif()
set_target_properties(test_json PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME json COMMAND test_json)

set(AHKDECK_POLICY_DIR "${CMAKE_SOURCE_DIR}/../.temp/policy_gate")
file(MAKE_DIRECTORY "${AHKDECK_POLICY_DIR}")
add_executable(test_aipolicy
    test/test_aipolicy.cpp
)
target_link_libraries(test_aipolicy PRIVATE core)
if(MSVC)
    target_compile_options(test_aipolicy PRIVATE /W4 /WX)
endif()
set_target_properties(test_aipolicy PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME aipolicy COMMAND test_aipolicy)
set_tests_properties(aipolicy PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_POLICY_DIR}")

# m243/A1: the --validate preflight gate (pure string logic + AiPolicy).
set(AHKDECK_PREFLIGHT_DIR "${CMAKE_SOURCE_DIR}/../.temp/preflight_gate")
file(MAKE_DIRECTORY "${AHKDECK_PREFLIGHT_DIR}")
add_executable(test_validatepreflight
    test/test_validatepreflight.cpp
)
target_link_libraries(test_validatepreflight PRIVATE core)
if(MSVC)
    target_compile_options(test_validatepreflight PRIVATE /W4 /WX)
endif()
set_target_properties(test_validatepreflight PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME validatepreflight COMMAND test_validatepreflight)
set_tests_properties(validatepreflight PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_PREFLIGHT_DIR}")

# m151: the ==UserScript== block parser behind the row menu's 信息 window.
add_executable(test_scriptheader
    test/test_scriptheader.cpp
)
target_link_libraries(test_scriptheader PRIVATE core)
if(MSVC)
    target_compile_options(test_scriptheader PRIVATE /W4 /WX)
endif()
set_target_properties(test_scriptheader PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME scriptheader COMMAND test_scriptheader)

# m160: the download verification (name + version only, per the user's rule)
# and the catalog rows the verifier depends on. Writes into %TEMP%.
add_executable(test_scriptcatalog
    test/test_scriptcatalog.cpp
)
target_link_libraries(test_scriptcatalog PRIVATE core)
if(MSVC)
    target_compile_options(test_scriptcatalog PRIVATE /W4 /WX)
endif()
set_target_properties(test_scriptcatalog PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME scriptcatalog COMMAND test_scriptcatalog)

# m227: groups are a view over the Scripts folder (settings.json is the only
# store). Pure data + the row plan, so the rules are testable without a window.
add_executable(test_scriptgroups
    test/test_scriptgroups.cpp
)
target_link_libraries(test_scriptgroups PRIVATE core)
if(MSVC)
    target_compile_options(test_scriptgroups PRIVATE /W4 /WX)
endif()
set_target_properties(test_scriptgroups PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME scriptgroups COMMAND test_scriptgroups)

# m257: closed Markdown subset used by release notes in update.json.
add_executable(test_markdown
    test/test_markdown.cpp
)
target_link_libraries(test_markdown PRIVATE core)
if(MSVC)
    target_compile_options(test_markdown PRIVATE /W4 /WX)
endif()
set_target_properties(test_markdown PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME markdown COMMAND test_markdown)

# m172: the exe compiler wrapper. Pure arms always run; the end-to-end arms
# drive the staged official compiler when it is present and SKIP otherwise.
# cwd = .temp/execompiler_gate; the wrapper's OWN temp capture files live
# under toolsExeDir\.temp, which the copy stage already creates.
set(AHKDECK_EXECOMPILER_DIR "${CMAKE_SOURCE_DIR}/../.temp/execompiler_gate")
file(MAKE_DIRECTORY "${AHKDECK_EXECOMPILER_DIR}")
add_executable(test_execompiler
    test/test_execompiler.cpp
)
target_link_libraries(test_execompiler PRIVATE core)
if(MSVC)
    target_compile_options(test_execompiler PRIVATE /W4 /WX)
endif()
set_target_properties(test_execompiler PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME execompiler COMMAND test_execompiler)
set_tests_properties(execompiler PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_EXECOMPILER_DIR}")


# ----------------------------------------------------------------------------
# m011 session gates: several scripts in one host process, and the machine
# readable journal.
#   session  - the test host (the CLI stays single-script on purpose) drives
#              three concurrent sessions plus the routing corner cases;
#   journal  - AHKDeck.exe --journal must yield one parseable JSON object per
#              line, because that stream is what an AI reads.
# Both need the patched kernel, so AHKDECK_KERNEL points at .build, and both run
# with cwd = .temp/session_gate. Heartbeats stay in that cwd; session logs now
# live next to the test exe (m051 portable: .temp/bin/Logs). Both are
# intermediates and must never land in the source tree (AGENTS.md rule 8).
# ----------------------------------------------------------------------------
set(AHKDECK_GATE_DIR "${CMAKE_SOURCE_DIR}/../.temp/session_gate")
file(MAKE_DIRECTORY "${AHKDECK_GATE_DIR}")
# m192: the kernel is the official interpreter EXE (patched), built by
# tools/build/build_kernel.bat into .temp/kernel_official. P2 gates point at it directly;
# P4 switches the shipped layout (.build root + tools retirement).
set(AHKDECK_KERNEL_EXE "${CMAKE_SOURCE_DIR}/../.temp/kernel_official/AutoHotkey64.exe")
set(AHKDECK_PROBE_DIR "${CMAKE_SOURCE_DIR}/test/session_gate/probe")

add_executable(session_gate
    test/session_gate/session_gate.cpp
)
target_link_libraries(session_gate PRIVATE core engine)
if(MSVC)
    target_compile_options(session_gate PRIVATE /W4 /WX)
endif()
set_target_properties(session_gate PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME session COMMAND session_gate "${AHKDECK_PROBE_DIR}")
set_tests_properties(session PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_GATE_DIR}"
    ENVIRONMENT "AHKDECK_KERNEL=${AHKDECK_KERNEL_EXE}")

add_test(NAME journal COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/session_gate/gate_journal.ps1"
    -Exe "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/AHKDeck.exe"
    -Probe "${AHKDECK_PROBE_DIR}")
set_tests_properties(journal PROPERTIES
    WORKING_DIRECTORY "${AHKDECK_GATE_DIR}"
    ENVIRONMENT "AHKDECK_KERNEL=${AHKDECK_KERNEL_EXE}")

# m214: CLI config helper - --mcp-init prints three parseable agent blocks,
# --mcp-install merges into a temporary USERPROFILE without clobbering others.
add_test(NAME mcp_init COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_mcp_init.ps1"
    -Exe "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/AHKDeck.exe")

# m222/D2: end-to-end temp cleanup. The ps1 launches the real deck window in a
# throwaway copy, so it is labelled "gui" like mcp_stdio: absent from the
# default headless pipeline, run by 5_test.bat under AHKDECK_GATE_UI=1.
add_test(NAME housekeeping_gate COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_housekeeping.ps1")
set_tests_properties(housekeeping_gate PROPERTIES
    LABELS "gui"
    TIMEOUT 120)

# m013: the shipped exe must not be a console image (rules-standing.md 13).
# The gate self-tests against session_gate.exe, which IS console subsystem, so a
# parser that calls everything "GUI" fails instead of passing vacuously.
add_test(NAME no_console COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_no_console.ps1"
    -Exe "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/AHKDeck.exe"
    -ConsoleSample "${AHKDECK_TEMP_BIN}/session_gate.exe")

# m072: AGENTS.md rule 2 needs a machine reader - the source tree holds
# hand-written sources only, never a compiler/interpreter artifact. It
# self-tests against a tree that MUST go red before it is trusted.
# p029: portable writes - automatic state must stay under the exe directory.
add_test(NAME portable_writes COMMAND "${CMAKE_COMMAND}" -E echo
    "portable-writes: checked by 5_test.bat shipping gate")
set_tests_properties(portable_writes PROPERTIES
    LABELS "shipping"
    TIMEOUT 60)
add_test(NAME source_tree COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/check_source_tree.ps1"
    -Root "${CMAKE_SOURCE_DIR}")
add_test(NAME source_tree_selftest COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/check_source_tree.ps1"
    -Root "${CMAKE_SOURCE_DIR}" -SelfTest)

# m107: --stats is the machine reader for the status bar's resource numbers -
# the same FormatResources() the deck draws, taken from the shipped exe. It
# proves the Win32 sampling runs (psapi + PDH) and that the CLI path can print
# one JSON line without touching the window.
add_test(NAME stats COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_stats.ps1"
    -Exe "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/AHKDeck.exe")

# m192 P5: kernel_pair (m190) is gone - there is no DLL and no tools\ base to
# pair. The invariant is now stronger: the package carries exactly ONE AHK PE,
# the official kernel EXE, byte-identical to the build in .temp\kernel_official.
# -SelfTest builds a deliberately polluted layout (DLL + tools\ copies) and
# demands the gate go RED; a gate that always says ok fails here.
add_test(NAME single_kernel COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_single_kernel.ps1"
    -BuildDir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    -KernelDir "${CMAKE_SOURCE_DIR}/../.temp/kernel_official")
add_test(NAME single_kernel_selftest COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_single_kernel.ps1"
    -BuildDir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    -KernelDir "${CMAKE_SOURCE_DIR}/../.temp/kernel_official"
    -SelfTest)

# m202: src/core/Version.h::kKernelVersion is the single source for every place
# the product names the official kernel. This gate asserts it still matches
# the pinned upstream tag (deps.txt), the ahkversion.h patch (string + numeric
# tuple) and the ProductVersion of the shipped AutoHotkey64.exe. -SelfTest
# poisons two of those copies and demands the checker go red.
add_test(NAME kernel_version COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_kernel_version.ps1"
    -Root "${CMAKE_SOURCE_DIR}"
    -BuildDir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
add_test(NAME kernel_version_selftest COMMAND powershell -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/test/shipping_gate/gate_kernel_version.ps1"
    -Root "${CMAKE_SOURCE_DIR}"
    -BuildDir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}"
    -SelfTest)

# ----------------------------------------------------------------------------
# m064: the MCP endpoint, in two halves.
#   mcp_selftest - no window, no model. It points the gate's own client at a
#                  deliberately wrong server and demands the cells go RED. A
#                  gate that cannot fail is not a gate, and m056-m060 are the
#                  proof of what happens when we forget that.
#   mcp_stdio    - the real handshake plus the closed loop (write -> run ->
#                  read the kernel's error -> fix -> pass) against the shipped
#                  exe. That exe is the deck window, so this one is labelled
#                  "gui" and 5_test.bat runs it only under AHKDECK_GATE_UI=1.
# ----------------------------------------------------------------------------
set(AHKDECK_MCP_DIR "${CMAKE_SOURCE_DIR}/../.temp/mcp_gate")
file(MAKE_DIRECTORY "${AHKDECK_MCP_DIR}")
find_program(AHKDECK_PYTHON NAMES python python3)
if(NOT AHKDECK_PYTHON)
    message(WARNING "python not found: the mcp gates (m064) are NOT registered")
    # A missing interpreter must never be a silent 22/22 green: register a
    # passing sentinel that prints the skip marker gate_no_skip.ps1 audits,
    # so 5_test.bat fails loudly (same contract as test_execompiler's arms).
    add_test(NAME mcp_python_missing COMMAND "${CMAKE_COMMAND}" -E echo
        "AHKDECK_SKIP: python not found, mcp_selftest and mcp_stdio not registered")
else()
    # m217: the fake server emits ensure_ascii=False JSON. Without UTF-8 mode a
    # PowerShell caller (no PYTHONUTF8/PYTHONIOENCODING in its environment) makes
    # python encode stdout as cp936 and the gate blocks in readline() until the
    # ctest timeout. Make the tests own their environment instead of relying on
    # the shell that happened to launch ctest.
    set(MCP_TEST_ENV "PYTHONUTF8=1;PYTHONIOENCODING=utf-8")

    add_test(NAME mcp_selftest COMMAND "${AHKDECK_PYTHON}"
        "${CMAKE_SOURCE_DIR}/test/mcp_gate/mcp_client.py" --selftest "${AHKDECK_MCP_DIR}")
    set_tests_properties(mcp_selftest PROPERTIES
        WORKING_DIRECTORY "${AHKDECK_MCP_DIR}"
        ENVIRONMENT "${MCP_TEST_ENV}"
        TIMEOUT 120)

    add_test(NAME mcp_stdio COMMAND "${AHKDECK_PYTHON}"
        "${CMAKE_SOURCE_DIR}/test/mcp_gate/mcp_client.py"
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/AHKDeck.exe" "${AHKDECK_MCP_DIR}")
    set_tests_properties(mcp_stdio PROPERTIES
        WORKING_DIRECTORY "${AHKDECK_MCP_DIR}"
        ENVIRONMENT "${MCP_TEST_ENV}"
        LABELS "gui"
        TIMEOUT 180)
    # m258: headless working copy - ID targeting, dirty preview isolation,
    # explicit save with backup, idempotence, conflict refusal and real run.
    add_test(NAME mcp_headless COMMAND "${AHKDECK_PYTHON}"
        "${CMAKE_SOURCE_DIR}/test/mcp_gate/test_headless_edit.py"
        "${AHKDECK_MCP_DIR}/headless")
    set_tests_properties(mcp_headless PROPERTIES
        WORKING_DIRECTORY "${AHKDECK_MCP_DIR}"
        ENVIRONMENT "${MCP_TEST_ENV}"
        TIMEOUT 120)
endif()

# ----------------------------------------------------------------------------
# Scripts folder in the release.
# m123: the deck ships no scripts and no menu bridge any more. Scripts live in
# their own repository and the user drops them into Scripts\ next to the exe;
# the gear cell pops the script's own tray menu with AHK_NOTIFYICON (0x0404),
# which needs no cooperation from the script, so a shipped include has nothing
# left to do. The one build duty that survives is creating the folder the deck
# scans - 6_package.ps1 refuses to package a build without .build\Scripts.
# The target keeps the deck_scripts name: 4_build.bat and the packaging list
# still report it by that name.
# ----------------------------------------------------------------------------
add_custom_target(deck_scripts ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Scripts"
    COMMENT "Ensuring .build/Scripts exists")

# External workspaces: JSON records + read-only local directory scanning.
add_executable(test_workspaces
    test/test_workspaces.cpp
)
target_link_libraries(test_workspaces PRIVATE core)
if(MSVC)
    target_compile_options(test_workspaces PRIVATE /W4 /WX)
endif()
set_target_properties(test_workspaces PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${AHKDECK_TEMP_BIN}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${AHKDECK_TEMP_BIN}")
add_test(NAME workspaces COMMAND test_workspaces)
