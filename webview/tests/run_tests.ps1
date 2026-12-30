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

    Write-Host "=== 4. Combined curl + webview + asyncio E2E tests ==="
    $port = 18942
    $pyCode = @"
import http.server, socketserver, json, urllib.parse

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *args): pass
    def _send(self, code, body):
        raw = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)
    def do_GET(self):
        p = urllib.parse.urlparse(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(p.query).items()}
        self._send(200, json.dumps({"method": "GET", "query": q}))
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        b = self.rfile.read(n).decode("utf-8") if n > 0 else "{}"
        self._send(200, json.dumps({"method": "POST", "json": json.loads(b)}))

class ReusableServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    allow_reuse_address = True
    daemon_threads = True

with ReusableServer(("127.0.0.1", $port), Handler) as srv:
    srv.serve_forever()
"@

    $tmpPy = Join-Path $env:TEMP ("zera_wv_srv_" + [guid]::NewGuid().ToString("N") + ".py")
    Set-Content -Path $tmpPy -Value $pyCode -Encoding UTF8
    $srvProc = Start-Process -FilePath "python" -ArgumentList @($tmpPy) -NoNewWindow -PassThru
    Start-Sleep -Milliseconds 350
    try {
        $env:ZERA_CURL_TEST_URL = "http://127.0.0.1:$port"
        & $zeraExe tests\test_curl_webview_e2e.zera
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } finally {
        Remove-Item Env:ZERA_CURL_TEST_URL -ErrorAction SilentlyContinue
        if ($srvProc -and -not $srvProc.HasExited) { Stop-Process -Id $srvProc.Id -Force }
        Remove-Item $tmpPy -ErrorAction SilentlyContinue
    }
} finally {
    Pop-Location
}
