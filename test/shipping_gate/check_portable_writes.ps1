# Portable-writes gate: automatic writes must stay under the exe directory.
#
# AHKDeck is a portable app. Runtime state is created next to AHKDeck.exe:
# settings.json, hotkeys.txt and <exe>\temp\{logs,backups,work,deleted}.
# This gate scans product sources for actual calls that read a system write
# root. Comments that explain "never in %APPDATA%" and test fixtures that build
# hostile paths are not product writes and are intentionally ignored.
#
# ASCII only (PowerShell 5 on a GBK console ate non-ASCII bytes before).
param(
    [string]$Root = "",
    [switch]$SelfTest
)
$ErrorActionPreference = 'Stop'

# Call shapes that would give the app an automatic write root outside its
# portable folder. USERPROFILE is allowed only in the explicit --mcp-install
# CLI (src/main.cpp).
$banned = @(
    'GetEnvironmentVariable[A-Za-z]*\s*\(\s*(?:L)?"APPDATA',
    'GetEnvironmentVariable[A-Za-z]*\s*\(\s*(?:L)?"LOCALAPPDATA',
    'GetEnvironmentVariable[A-Za-z]*\s*\(\s*(?:L)?"TEMP"',
    'GetTempPath[A-Za-z]*\s*\(',
    'Reg(?:SetValue|CreateKey|DeleteValue)\w*\s*\(',
    'SHGet(?:FolderPath|KnownFolderPath)\w*\s*\('
)
$userProfileAllow = @('src\main.cpp')

function Find-Violations([string]$treeRoot) {
    $hits = New-Object System.Collections.Generic.List[string]
    $src = Join-Path $treeRoot 'src'
    if (-not (Test-Path -LiteralPath $src)) { $src = Join-Path $treeRoot '.main\src' }
    if (-not (Test-Path -LiteralPath $src)) { $hits.Add('src directory not found'); return $hits }
    $files = @(Get-ChildItem -LiteralPath $src -Recurse -File -Include '*.cpp', '*.h' -ErrorAction Stop)
    foreach ($file in $files) {
	        $full = $file.FullName
	        $marker = $full.ToLowerInvariant().LastIndexOf("\src\")
	        $rel = if ($marker -ge 0) { $full.Substring($marker + 1) } else { $full }
        $text = [IO.File]::ReadAllText($file.FullName)
        foreach ($pat in $banned) {
            if ([regex]::IsMatch($text, $pat, 'IgnoreCase')) { $hits.Add(("{0}: {1}" -f $rel, $pat)) }
        }
        if ($rel -notin $userProfileAllow -and
            [regex]::IsMatch($text, 'GetEnvironmentVariable[A-Za-z]*\s*\(\s*(?:L)?"USERPROFILE', 'IgnoreCase')) {
            $hits.Add(("{0}: USERPROFILE" -f $rel))
        }
    }
    return $hits
}

if ($SelfTest) {
    $base = Join-Path $env:TEMP ('ahkdeck_portable_selftest_' + [guid]::NewGuid().ToString('N'))
    $bad = Join-Path $base 'bad'
    $good = Join-Path $base 'good'
    New-Item -ItemType Directory -Path (Join-Path $bad 'src\core') -Force | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $good 'src\core') -Force | Out-Null
    [IO.File]::WriteAllText((Join-Path $bad 'src\core\evil.cpp'), 'GetEnvironmentVariableW(L"APPDATA", b, 10);')
    [IO.File]::WriteAllText((Join-Path $good 'src\core\good.cpp'), 'std::wstring p = AppTempDir(kTempLogs); // never in %APPDATA%')
    try {
        $badHits = @(Find-Violations $bad)
        $goodHits = @(Find-Violations $good)
        $ok = ($badHits.Count -gt 0) -and ($goodHits.Count -eq 0)
        Write-Output ("selftest bad={0} good={1} ok={2}" -f $badHits.Count, $goodHits.Count, $ok)
        if (-not $ok) { exit 1 }
        exit 0
    }
    finally {
        Remove-Item -LiteralPath $base -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ([string]::IsNullOrEmpty($Root)) { $Root = Join-Path $PSScriptRoot '..\..' }
$root = (Resolve-Path -LiteralPath $Root).Path
$hits = @(Find-Violations $root)
foreach ($h in $hits) { Write-Output ("  [X] " + $h) }
if ($hits.Count -gt 0) {
    Write-Output ("portable-writes: {0} violation(s)" -f $hits.Count)
    exit 1
}
Write-Output 'portable-writes: OK (no automatic writes outside the exe directory)'
exit 0
