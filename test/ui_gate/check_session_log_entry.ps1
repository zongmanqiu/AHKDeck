# check_session_log_entry.ps1 - m260: the row menu must expose a visible
# session-log entry, and the no-log hint must not be written into Append(),
# which is dead since m258 (mShowEditor=false).
#
# Usage: powershell -File check_session_log_entry.ps1 [-Root <dir>] [-SelfTest]

param(
    [string]$Root = "",
    [switch]$SelfTest
)

$ErrorActionPreference = "Stop"

function Find-Violations([string]$text) {
    $hits = @()
    $start = $text.IndexOf('void DeckWindow::ShowContextMenu(int aIndex)')
    $end = $text.IndexOf('void DeckWindow::ShowGroupContextMenu(', $start)
    if ($start -lt 0 -or $end -lt $start) {
        return @('DeckWindow::ShowContextMenu body not found')
    }
    $menu = $text.Substring($start, $end - $start)
    if ($menu -notmatch 'add\s*\([^\)]*,\s*10\s*\)') {
        $hits += 'row menu lost id 10 (session log entry)'
    }
    if ($menu -notmatch 'OpenSessionLog\s*\(\s*aIndex\s*\)') {
        $hits += 'row menu does not call OpenSessionLog(aIndex)'
    }
    $fnStart = $text.IndexOf('void DeckWindow::OpenSessionLog(int aIndex)')
    if ($fnStart -lt 0) {
        return @('DeckWindow::OpenSessionLog body not found')
    }
    $fnEnd = $text.IndexOf('void DeckWindow::AppendRecord(', $fnStart)
    if ($fnEnd -lt $fnStart) { $fnEnd = $text.Length }
    $fn = [regex]::Replace($text.Substring($fnStart, $fnEnd - $fnStart), '(?m)//.*$', '')
    if ($fn -match '\bAppend\s*\(') {
        $hits += 'OpenSessionLog still writes its hint into Append() (invisible since m258)'
    }
    if ($fn -notmatch 'ShowInfoDialog\s*\(') {
        $hits += 'OpenSessionLog has no visible dialog for the no-log hint'
    }
    return $hits
}

if ($SelfTest) {
    $good = @'
void DeckWindow::ShowContextMenu(int aIndex)
{
	add("Session Log", 10);
	case 10: OpenSessionLog(aIndex); break;
}
void DeckWindow::ShowGroupContextMenu(int aGroup) {}
void DeckWindow::OpenSessionLog(int aIndex)
{
	ShowInfoDialog("Session Log", groups, mRoundedCorners, mWindowShadow);
	ShellExecuteW(nullptr, L"open", L"notepad.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}
void DeckWindow::AppendRecord(const ErrorRecord &aRecord) {}
'@
    $badDeadHint = @'
void DeckWindow::ShowContextMenu(int aIndex)
{
	add("Session Log", 10);
	case 10: OpenSessionLog(aIndex); break;
}
void DeckWindow::ShowGroupContextMenu(int aGroup) {}
void DeckWindow::OpenSessionLog(int aIndex)
{
	Append("[ui] no session log yet");
}
void DeckWindow::AppendRecord(const ErrorRecord &aRecord) {}
'@
    $badNoEntry = @'
void DeckWindow::ShowContextMenu(int aIndex)
{
	add("Open Folder", 9);
}
void DeckWindow::ShowGroupContextMenu(int aGroup) {}
void DeckWindow::OpenSessionLog(int aIndex)
{
	ShowInfoDialog("Session Log", groups, mRoundedCorners, mWindowShadow);
}
void DeckWindow::AppendRecord(const ErrorRecord &aRecord) {}
'@
    if (@(Find-Violations $good).Count -ne 0) {
        Write-Output "selftest: the healthy sample was flagged"
        exit 1
    }
    if (@(Find-Violations $badDeadHint).Count -lt 1) {
        Write-Output "selftest: Append() dead hint was NOT caught"
        exit 1
    }
    if (@(Find-Violations $badNoEntry).Count -lt 1) {
        Write-Output "selftest: missing row-menu entry was NOT caught"
        exit 1
    }
    Write-Output "selftest: healthy sample clean; dead hint and missing entry caught"
    exit 0
}

if ([string]::IsNullOrEmpty($Root)) {
    $Root = Split-Path (Split-Path (Split-Path (Split-Path $MyInvocation.MyCommand.Path -Parent) -Parent) -Parent) -Parent
}
$ui = Join-Path $Root ".main\src\ui\DeckUI.cpp"
if (-not (Test-Path $ui)) {
    Write-Output "session-log-entry: cannot find $ui"
    exit 1
}
$text = [System.IO.File]::ReadAllText($ui, [System.Text.Encoding]::UTF8)
$violations = @(Find-Violations $text)
foreach ($v in $violations) { Write-Output ("  [X] " + $v) }
if ($violations.Count -gt 0) {
    Write-Output ("session-log-entry: " + $violations.Count + " violation(s)")
    exit 1
}
Write-Output "session-log-entry: OK (visible row-menu log entry, no dead Append hint)"
exit 0
