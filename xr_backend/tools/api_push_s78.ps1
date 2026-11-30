$ErrorActionPreference = 'Stop'
Set-Location 'C:\Users\Administrator\Desktop\mi_integration\Mine-imator'
$rel = git diff --name-only --diff-filter=ACMR ab225a7 HEAD
$files = @(); $paths = @()
foreach ($r in $rel) {
    $p = Join-Path (Get-Location) $r
    if (-not (Test-Path $p)) { Write-Host "SKIP (missing): $r"; continue }
    $files += $p
    $paths += ($r -replace '\\', '/')
}
Write-Host ("pushing " + $files.Count + " files")
& (Join-Path (Get-Location) 'xr_backend\tools\api-push-files.ps1') -Files $files -RepoPaths $paths
