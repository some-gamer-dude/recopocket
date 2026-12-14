# Runs the transport parity fixture suite (plan Stage 2 / RP-WP02, fixtures T-01..T-17).
#
# Each fixture runs in its own process because the adapter reads its test-aid environment once.
#
# Usage:  pwsh -File tests/transport/run_parity.ps1
#         pwsh -File tests/transport/run_parity.ps1 -Exe path/to/transport_parity.exe
#
# The script is path independent: it locates the fixture binary relative to the repository root,
# so it works from a clean checkout as well as from the developer's working tree.
param(
  [string]$Exe = '',
  [string]$Log = ''
)

$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not $Exe) { $Exe = Join-Path $root 'build\transport\transport_parity.exe' }
if (-not $Log) { $Log = Join-Path $root 'build\transport\parity_results.txt' }
if (-not (Test-Path $Exe)) {
  Write-Output "fixture binary not found: $Exe"
  Write-Output "build it first:  python tools/build_all.py transport"
  exit 2
}

$fixtures = @('T-01','T-02','T-03','T-04','T-05','T-06','T-07a','T-07b','T-08','T-09','T-10','T-11','T-12','T-13','T-14','T-15','T-16','T-17')
if (Test-Path $Log) { Remove-Item $Log }
$pass = 0; $fail = 0
foreach ($f in $fixtures) {
  $out = & $Exe $f 2>&1 | Out-String
  $out | Add-Content -Path $Log
  $line = ($out -split "`r?`n" | Where-Object { $_ -match '^\S+\s+.*\s(PASS|FAIL)$' } | Select-Object -First 1)
  if ($line -match '\sFAIL$') { $fail++; Write-Output $line } else { $pass++; Write-Output $line }
}
Write-Output ''
Write-Output "transport parity: $pass passed, $fail failed (of $($fixtures.Count))"
Write-Output "log: $Log"
if ($fail) { exit 1 }
