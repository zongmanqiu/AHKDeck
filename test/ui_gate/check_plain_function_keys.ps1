# check_plain_function_keys.ps1 - m258: DeckWindow::handle must have no bare F-key fallback.
#
# Before m258 the window claimed F2/F5/F6/F7/F8/F9/F11 behind plain/explicitBinding
# guards. Those fallbacks are gone: only shortcuts explicitly bound in the command
# table reach DispatchShortcut(). This gate fails if a raw FL_F+n comparison ever
# returns to the handler.
#
# Usage: powershell -File check_plain_function_keys.ps1 [-Root <dir>] [-SelfTest]

param(
    [string]$Root = "",
    [switch]$SelfTest
)

$ErrorActionPreference = "Stop"

function Find-Violations([string]$text) {
    $hits = @()
    $start = $text.IndexOf('int DeckWindow::handle(int aEvent)')
    if ($start -lt 0) {
        return @('DeckWindow::handle(int aEvent) body not found')
    }
    $end = $text.IndexOf('void DeckWindow::resize(', $start)
    if ($end -lt 0) { $end = $text.Length }
    $body = [regex]::Replace($text.Substring($start, $end - $start), '(?m)//.*$', '')
    $matches = [regex]::Matches($body, 'FL_F\s*\+\s*\d+')
    foreach ($m in $matches) {
        $hits += ('bare F-key fallback in DeckWindow::handle: ' + $m.Value.Trim())
    }
    return $hits
}

if ($SelfTest) {
    $good = @'
int DeckWindow::handle(int aEvent)
{
    if ((aEvent == FL_KEYDOWN || aEvent == FL_SHORTCUT) && DispatchShortcut())
        return 1;
    return Fl_Double_Window::handle(aEvent);
}
void DeckWindow::resize(int x, int y, int w, int h) {}
'@
    $badF2 = @'
int DeckWindow::handle(int aEvent)
{
    const int key = Fl::event_key();
    if (key == FL_F + 2) return 1;
    return Fl_Double_Window::handle(aEvent);
}
void DeckWindow::resize(int x, int y, int w, int h) {}
'@
    $badF6 = @'
int DeckWindow::handle(int aEvent)
{
    const int aKey = Fl::event_key();
    if (aKey == FL_F+6) return 1;
    return Fl_Double_Window::handle(aEvent);
}
void DeckWindow::resize(int x, int y, int w, int h) {}
'@
    if (@(Find-Violations $good).Count -ne 0) {
        Write-Output "selftest: the fallback-free sample was flagged"
        exit 1
    }
    if (@(Find-Violations $badF2).Count -lt 1) {
        Write-Output "selftest: a bare F2 fallback was NOT caught"
        exit 1
    }
    if (@(Find-Violations $badF6).Count -lt 1) {
        Write-Output "selftest: a bare F6 fallback was NOT caught"
        exit 1
    }
    Write-Output "selftest: fallback-free sample clean; bare F2 and F6 caught"
    exit 0
}

if ([string]::IsNullOrEmpty($Root)) {
    $Root = Split-Path (Split-Path (Split-Path (Split-Path $MyInvocation.MyCommand.Path -Parent) -Parent) -Parent) -Parent
}
$ui = Join-Path $Root ".main\src\ui\DeckUI.cpp"
if (-not (Test-Path $ui)) {
    Write-Output "plain-function-keys: cannot find $ui"
    exit 1
}
$text = [System.IO.File]::ReadAllText($ui)
$violations = @(Find-Violations $text)
foreach ($v in $violations) { Write-Output ("  [X] " + $v) }
if ($violations.Count -gt 0) {
    Write-Output ("plain-function-keys: " + $violations.Count + " violation(s)")
    exit 1
}
Write-Output "plain-function-keys: OK (no bare F-key fallback in DeckWindow::handle)"
exit 0
