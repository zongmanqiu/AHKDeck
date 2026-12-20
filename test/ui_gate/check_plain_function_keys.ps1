# check_plain_function_keys.ps1 - m254: raw F-key fallbacks must be plain-only.
#
# Why: Fl::event_key() reports FL_F+n even while Alt/Ctrl/Shift is held. The
# window's toolbar-less F2/F5/F6/F7/F8/F9/F11 fallbacks used to compare the key
# alone, so an unregistered Alt+F6 still restarted the selected script.
# They must sit behind `plain` (no Ctrl/Shift/Alt/Meta) computed from
# Fl::event_state(), and behind `explicitBinding` so an explicit bare-F global
# hotkey owns the key instead of the selected-row fallback.
#
# Usage: powershell -File check_plain_function_keys.ps1 [-Root <dir>] [-SelfTest]

param(
    [string]$Root = "",
    [switch]$SelfTest
)

$ErrorActionPreference = "Stop"
$expectedKeys = @(2, 5, 6, 7, 8, 9, 11)

function Find-Violations([string]$text) {
    $hits = @()
    $start = $text.IndexOf('int DeckWindow::handle(int aEvent)')
    if ($start -lt 0) {
        return @('DeckWindow::handle(int aEvent) body not found')
    }
    $end = $text.IndexOf('void DeckWindow::resize(', $start)
    if ($end -lt 0) { $end = $text.Length }
    $body = $text.Substring($start, $end - $start)
    if ($body -notmatch 'Fl::event_state\(\)\s*&\s*\(FL_CTRL\s*\|\s*FL_SHIFT\s*\|\s*FL_ALT\s*\|\s*FL_META\)') {
        $hits += 'DeckWindow::handle no longer computes modifier state including ALT/META'
    }
    if ($body -notmatch 'const\s+bool\s+plain\s*=\s*mods\s*==\s*0\s*;') {
        $hits += 'the no-modifier plain flag is missing'
    }
    $matches = [regex]::Matches($body, 'if\s*\(([^)]*?key\s*==\s*FL_F\s*\+\s*(\d+)[^)]*)\)')
    $seen = @{}
    foreach ($m in $matches) {
        $n = [int]$m.Groups[2].Value
        $cond = $m.Groups[1].Value
        if ($seen.ContainsKey($n)) {
            $hits += ("duplicate raw F-key fallback FL_F+" + $n)
        }
        $seen[$n] = $true
        if ($cond -notmatch '(^|[^A-Za-z_])plain([^A-Za-z_]|$)') {
            $hits += ("raw function-key fallback lacks plain guard: " + $m.Value.Trim())
        }
        if ($cond -notmatch '(^|[^A-Za-z_])explicitBinding([^A-Za-z_]|$)') {
            $hits += ("raw function-key fallback lacks explicitBinding guard: " + $m.Value.Trim())
        }
    }
    foreach ($k in $expectedKeys) {
        if (-not $seen.ContainsKey($k)) {
            $hits += ("raw F-key fallback FL_F+" + $k + " is missing")
        }
    }
    foreach ($k in @($seen.Keys)) {
        if ($expectedKeys -notcontains $k) {
            $hits += ("unexpected raw F-key fallback FL_F+" + $k + " (update this gate deliberately)")
        }
    }
    return $hits
}

if ($SelfTest) {
    $good = @'
int DeckWindow::handle(int aEvent)
{
    const unsigned mods = Fl::event_state() & (FL_CTRL | FL_SHIFT | FL_ALT | FL_META);
    const bool plain = mods == 0;
    const bool explicitBinding = false;
    if (plain && !explicitBinding && key == FL_F + 2) {}
    if (plain && !explicitBinding && key == FL_F + 5) {}
    if (plain && !explicitBinding && key == FL_F + 6) {}
    if (plain && !explicitBinding && key == FL_F + 7) {}
    if (plain && !explicitBinding && key == FL_F + 8) {}
    if (plain && !explicitBinding && key == FL_F + 9) {}
    if (plain && !explicitBinding && key == FL_F + 11) {}
}
void DeckWindow::resize(int x, int y, int w, int h) {}
'@
    if (@(Find-Violations $good).Count -ne 0) {
        Write-Output "selftest: the good sample was flagged"
        exit 1
    }
    $unguarded = $good.Replace('if (plain && !explicitBinding && key == FL_F + 6)', 'if (key == FL_F + 6)')
    if (@(Find-Violations $unguarded).Count -lt 1) {
        Write-Output "selftest: an unguarded F6 fallback was NOT caught"
        exit 1
    }
    $missing = $good.Replace('if (plain && !explicitBinding && key == FL_F + 11) {}', '')
    if (@(Find-Violations $missing).Count -lt 1) {
        Write-Output "selftest: a missing F11 fallback was NOT caught"
        exit 1
    }
    $duplicate = $good.Replace('if (plain && !explicitBinding && key == FL_F + 11) {}', 'if (plain && !explicitBinding && key == FL_F + 2) {}')
    if (@(Find-Violations $duplicate).Count -lt 1) {
        Write-Output "selftest: a duplicate F2 replacing F11 was NOT caught"
        exit 1
    }
    $unguardedExplicit = $good.Replace('if (plain && !explicitBinding && key == FL_F + 8)', 'if (plain && key == FL_F + 8)')
    if (@(Find-Violations $unguardedExplicit).Count -lt 1) {
        Write-Output "selftest: a fallback without explicitBinding guard was NOT caught"
        exit 1
    }
    Write-Output "selftest: good sample clean; unguarded F6, missing F11, duplicate F2 and missing explicitBinding caught"
    exit 0
}

if ([string]::IsNullOrEmpty($Root)) {
    $Root = Split-Path (Split-Path (Split-Path (Split-Path $MyInvocation.MyCommand.Path -Parent) -Parent) -Parent) -Parent
}
$ui = Join-Path $Root ".main\ui\DeckUI.cpp"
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
Write-Output "plain-function-keys: OK (modifier mask checked; F2/F5/F6/F7/F8/F9/F11 all plain + explicitBinding guarded)"
exit 0
