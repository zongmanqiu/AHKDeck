# check_session_log_entry.ps1 - m260/m261: the row menu must expose a visible
# session-log entry, the no-log hint must not be written into Append() (dead
# since m258), and the failed-row gutter must show a tooltip pointing at it.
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
    $sbStart = $text.IndexOf('class ScriptBrowser : public Fl_Browser')
    $sbEnd = $text.IndexOf('void item_draw(void *item', $sbStart)
    if ($sbStart -lt 0 -or $sbEnd -lt $sbStart) {
        $hits += 'ScriptBrowser::handle body not found'
    } else {
        $sb = $text.Substring($sbStart, $sbEnd - $sbStart)
        if ($sb -notmatch 'LastRunFailed\s*\(') {
            $hits += 'failed-row gutter hint is not gated on LastRunFailed()'
        }
        if ($sb -notmatch 'GutterCellRect\s*\(') {
            $hits += 'failed-row gutter hint does not hit-test the gutter'
        }
        if ($sb -notmatch 'Fl_Tooltip::enter_area\s*\(' -or $sb -notmatch 'mFailHint\s*=') {
            $hits += 'failed-row gutter has no Fl_Tooltip hint'
        }
        if ($sb -notmatch 'Fl_Tooltip::exit\s*\(') {
            $hits += 'failed-row gutter hint never clears on leave'
        }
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
class ScriptBrowser : public Fl_Browser
{
	int handle(int aEvent) override
	{
		if (mOwner->LastRunFailed(mOwner->IndexOfLine(hoverLine))) {
			int bx = 0, by = 0, bw = 0, bh = 0;
			bbox(bx, by, bw, bh);
			int gx = 0, gw = 0;
			mOwner->GutterCellRect(bx, gx, gw);
			mFailHint = "session log hint";
			Fl_Tooltip::enter_area(this, gx, 0, gw, h(), mFailHint.c_str());
		} else {
			Fl_Tooltip::exit(this);
		}
		return 1;
	}
	void item_draw(void *item, int X, int Y, int W, int H) const override {}
};
'@
    $badNoHint = @'
void DeckWindow::ShowContextMenu(int aIndex)
{
	add("Session Log", 10);
	case 10: OpenSessionLog(aIndex); break;
}
void DeckWindow::ShowGroupContextMenu(int aGroup) {}
void DeckWindow::OpenSessionLog(int aIndex)
{
	ShowInfoDialog("Session Log", groups, mRoundedCorners, mWindowShadow);
}
void DeckWindow::AppendRecord(const ErrorRecord &aRecord) {}
class ScriptBrowser : public Fl_Browser
{
	int handle(int aEvent) override { return 1; }
	void item_draw(void *item, int X, int Y, int W, int H) const override {}
};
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
class ScriptBrowser : public Fl_Browser
{
	int handle(int aEvent) override
	{
		if (mOwner->LastRunFailed(mOwner->IndexOfLine(hoverLine))) {
			int bx = 0, by = 0, bw = 0, bh = 0;
			bbox(bx, by, bw, bh);
			int gx = 0, gw = 0;
			mOwner->GutterCellRect(bx, gx, gw);
			mFailHint = "session log hint";
			Fl_Tooltip::enter_area(this, gx, 0, gw, h(), mFailHint.c_str());
		} else {
			Fl_Tooltip::exit(this);
		}
		return 1;
	}
	void item_draw(void *item, int X, int Y, int W, int H) const override {}
};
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
class ScriptBrowser : public Fl_Browser
{
	int handle(int aEvent) override
	{
		if (mOwner->LastRunFailed(mOwner->IndexOfLine(hoverLine))) {
			int bx = 0, by = 0, bw = 0, bh = 0;
			bbox(bx, by, bw, bh);
			int gx = 0, gw = 0;
			mOwner->GutterCellRect(bx, gx, gw);
			mFailHint = "session log hint";
			Fl_Tooltip::enter_area(this, gx, 0, gw, h(), mFailHint.c_str());
		} else {
			Fl_Tooltip::exit(this);
		}
		return 1;
	}
	void item_draw(void *item, int X, int Y, int W, int H) const override {}
};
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
    if (@(Find-Violations $badNoHint).Count -lt 1) {
        Write-Output "selftest: missing gutter failure tooltip was NOT caught"
        exit 1
    }
    Write-Output "selftest: healthy sample clean; dead hint, missing entry and missing tooltip caught"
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
Write-Output "session-log-entry: OK (visible row-menu log entry, gutter failure tooltip, no dead Append hint)"
exit 0
