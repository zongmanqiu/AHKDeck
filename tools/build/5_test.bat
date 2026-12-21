@echo off
REM ============================================================================
REM 5_test.bat - run the test suite. This is a GATE, not a report.
REM ----------------------------------------------------------------------------
REM ctest in .temp\cmake_build; ANY failing test returns exit code 1 so chained
REM callers (full.bat) and the human both see a red pipeline.
REM   AHKDECK_CHAINED=1   suppress the final "press any key" (set by full.bat)
REM ============================================================================

setlocal enabledelayedexpansion

call "%~dp0_common.bat"
if %ERRORLEVEL% neq 0 (
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)

echo ======================================
echo    AHKDeck  [5/5] tests
echo ======================================
echo.

REM ---- gate: AHK_H-only builtin names must not leak into shipped AHK code -------
REM The 38 names in ahkh_only_names.txt do not exist in official AutoHotkey, so
REM any script using them silently stops being "runs like official".
echo   checking AHK_H-only builtin names (m004 phase C)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\kernel_gate\check_kernel_names.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] shipped AHK code uses AutoHotkey_H-only builtin names
    echo           see .main\test\kernel_gate\ahkh_only_names.txt
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
echo.

REM ---- gate: Fl_Choice items must be separated by '|', never by a newline -------
REM add("A\nB") is ONE item: value() cannot reach the rest, the callback reports
REM -1 and the box draws the middle line of the single label - so the widget looks
REM alive and is not. Neither the compiler nor a runtime gate notices.
REM ---- gate: the console must stay writable without an open file (m067) ----
REM Four filters used to hide it: Append() required mEditPath, the receipts and
REM records required a matching owner, StartPath only claimed it for the open file.
REM A one-shot run from the list then printed nothing at all while every test
REM stayed green - only a text gate can keep that shape from coming back.
echo   checking console ownership rules (m067)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_console_owner.ps1" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the console-owner gate cannot catch its own bad sample
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_console_owner.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the console can go silent again - see the rules above
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
echo.

echo   checking Fl_Choice item separators (m024)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_choice_labels.ps1" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the choice-label gate cannot catch its own bad sample
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_choice_labels.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] a dropdown is filled with a newline-separated string
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
echo.

REM ---- gate: every dialog wears the main window frame (m073) -----------------
REM One skeleton (DeckDialog), one ring colour, one scrollbar kit, one centering
REM entry. Before m073 the hotkey dialog was an Fl_Window with a native caption:
REM no glow, no ring, no centering - a second look for the same product.
echo   checking dialog chrome kit (m073)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_chrome_kit.ps1" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the chrome-kit gate cannot catch its own bad sample
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_chrome_kit.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] a dialog drifted off the shared chrome kit - see the rules above
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
REM ---- gate: the empty script list must say what to do (m125) ---------------
REM No sample scripts ship any more, so an empty list is the first-run state. The
REM hint must separate it from "the filter hid every row" - only ScriptCount()
REM can tell those apart - and ScanScripts must create the Scripts folder before
REM scanning, or an extractor that drops empty directories wins.
echo   checking empty-list hint and Scripts recovery (m125)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_empty_state.ps1" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the empty-state gate cannot catch its own bad sample
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_empty_state.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the empty-list hint or the Scripts recovery is gone
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
REM ---- gate: DeckWindow::handle has no raw F-key fallback (m258) -------------
REM m258 removed the old F2/F5/F6/F7/F8/F9/F11 fallbacks. Only shortcuts bound
REM in the command table may reach DispatchShortcut().
echo   checking absence of raw function-key fallbacks (m258)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_plain_function_keys.ps1" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the no-fallback gate cannot catch its own bad sample
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\ui_gate\check_plain_function_keys.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] a raw function-key fallback leaked back into DeckWindow::handle
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
echo.

if not exist "%BUILD_DIR%\CMakeCache.txt" (
    echo   [ERROR] %BUILD_DIR% is not configured - run 4_build.bat first
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)

cd /d "%BUILD_DIR%"
REM -LE gui keeps the default pipeline headless (the user's standing rule: gates
REM that open a window are opt-in). mcp_stdio (m064) is the labelled one so far.
REM m195: capture verbose output so the skip audit can see INSIDE each test.
REM A green ctest summary proves nothing about a branch that never ran - the
REM m193 end-to-end arms once reported 21/21 while both were skipped.
set "GATE_LOG=%BUILD_DIR%\gate_ctest_verbose.log"
ctest -V --output-on-failure -LE gui > "!GATE_LOG!" 2>&1
if !ERRORLEVEL! neq 0 (
    type "!GATE_LOG!"
    echo.
    echo   [ERROR] tests failed - build does not pass
    echo           details above; set AHKDECK_SKIP_TESTS=1 to compile without tests
    echo.
    cd /d "%SCRIPT_DIR%."
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
echo   checking portable runtime writes...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\shipping_gate\check_portable_writes.ps1" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the portable-writes gate cannot catch its own bad sample
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\shipping_gate\check_portable_writes.ps1" -Root "%PROJECT_ROOT%"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] automatic writes outside the portable app directory
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
echo   checking skipped test branches (m195)...
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\shipping_gate\gate_no_skip.ps1" -Log "!GATE_LOG!" -SelfTest
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] the skip audit cannot catch its own bad sample
    cd /d "%SCRIPT_DIR%."
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%MAIN_DIR%\test\shipping_gate\gate_no_skip.ps1" -Log "!GATE_LOG!"
if !ERRORLEVEL! neq 0 (
    echo   [ERROR] a conditional test branch was skipped - the green summary above is not a pass
    cd /d "%SCRIPT_DIR%."
    if not "!AHKDECK_CHAINED!"=="1" pause
    exit /b 1
)

REM ---- opt-in: the window-launching gates (m064 MCP stdio closed loop) --------
if "!AHKDECK_GATE_UI!"=="1" (
    echo   running GUI-labelled gates ^(AHKDECK_GATE_UI=1^)...
    ctest --output-on-failure -L gui
    if !ERRORLEVEL! neq 0 (
        echo.
        echo   [ERROR] a GUI-labelled gate failed - see the cell list above
        echo.
        cd /d "%SCRIPT_DIR%."
        if not "!AHKDECK_CHAINED!"=="1" pause
        exit /b 1
    )
)

echo   all tests passed
echo.
cd /d "%SCRIPT_DIR%."
if not "!AHKDECK_CHAINED!"=="1" pause
exit /b 0
