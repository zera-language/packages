$ErrorActionPreference = "Stop"
$pkgDir = Split-Path -Parent $PSScriptRoot
$repoRoot = Split-Path -Parent $pkgDir
$env:ZERA_PACKAGES_PATH = $repoRoot
$zeraExe = "D:\Programing\Zera Programming Language\zera\build\bin\zera.exe"
if (-not (Test-Path $zeraExe)) { $zeraExe = "zera" }

Push-Location $pkgDir
try {
    Write-Host "=== 1. C++ native unit tests (wv_security.h) ==="
    make test-native
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "=== 2. Zera WebView unit tests ==="
    & $zeraExe tests\test_unit.zera
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "=== 3. Live WebView2 E2E tests ==="
    & $zeraExe tests\test_e2e.zera
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} finally {
    Pop-Location
}
