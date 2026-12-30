$ErrorActionPreference = "Stop"
$pkgDir = Split-Path -Parent $PSScriptRoot
$repoRoot = Split-Path -Parent $pkgDir
$env:ZERA_PACKAGES_PATH = $repoRoot
$zeraExe = "D:\Programing\Zera Programming Language\zera\build\bin\zera.exe"
if (-not (Test-Path $zeraExe)) { $zeraExe = "zera" }

Push-Location $pkgDir
try {
    Write-Host "=== 1. C native unit tests (curl_internal.h) ==="
    make test-native
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "=== 2. Zera unit tests ==="
    & $zeraExe tests\test_unit.zera
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "=== 3. HTTP integration tests (local Python server) ==="
    $port = 18941
    $pyCode = @"
import http.server, socketserver, json, time, urllib.parse, threading

flaky_counts = {}
lock = threading.Lock()

class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *args): pass
    def _send(self, code, body, ctype="application/json"):
        raw = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("X-Zera-Server", "ok")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(raw)
    def _handle(self):
        parsed = urllib.parse.urlparse(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(parsed.query).items()}
        length = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(length).decode("utf-8") if length > 0 else ""
        if parsed.path == "/echo":
            try: j = json.loads(body) if body else None
            except Exception: j = None
            hdrs = {k: v for k, v in self.headers.items()}
            self._send(200, json.dumps({"method": self.command, "query": q, "headers": hdrs, "body": body, "json": j}))
        elif parsed.path == "/slow":
            ms = int(q.get("ms", "100"))
            time.sleep(ms / 1000.0)
            self._send(200, json.dumps({"query": q, "slept": ms}))
        elif parsed.path == "/flaky":
            fid = q.get("id", "default")
            fail_n = int(q.get("fail", "2"))
            with lock:
                flaky_counts[fid] = flaky_counts.get(fid, 0) + 1
                n = flaky_counts[fid]
            if n <= fail_n:
                self._send(503, json.dumps({"attempts": n, "error": "temporary"}))
            else:
                self._send(200, json.dumps({"attempts": n, "ok": True}))
        elif parsed.path == "/blob":
            self._send(200, "ZERA-CURL-STREAM-PAYLOAD-0123456789", "text/plain")
        elif parsed.path == "/not-found":
            self._send(404, json.dumps({"error": "not found"}))
        else:
            self._send(200, json.dumps({"path": parsed.path}))
    def do_GET(self): self._handle()
    def do_POST(self): self._handle()
    def do_PUT(self): self._handle()
    def do_PATCH(self): self._handle()
    def do_DELETE(self): self._handle()
    def do_HEAD(self): self._handle()
    def do_OPTIONS(self): self._handle()

class ReusableServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    allow_reuse_address = True
    daemon_threads = True

with ReusableServer(("127.0.0.1", $port), Handler) as srv:
    srv.serve_forever()
"@

    $tmpPy = Join-Path $env:TEMP ("zera_curl_srv_" + [guid]::NewGuid().ToString("N") + ".py")
    Set-Content -Path $tmpPy -Value $pyCode -Encoding UTF8
    $srvProc = Start-Process -FilePath "python" -ArgumentList @($tmpPy) -NoNewWindow -PassThru
    Start-Sleep -Milliseconds 350
    try {
        $env:ZERA_CURL_TEST_URL = "http://127.0.0.1:$port"
        & $zeraExe tests\test_integration.zera
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } finally {
        Remove-Item Env:ZERA_CURL_TEST_URL -ErrorAction SilentlyContinue
        if ($srvProc -and -not $srvProc.HasExited) { Stop-Process -Id $srvProc.Id -Force }
        Remove-Item $tmpPy -ErrorAction SilentlyContinue
    }
} finally {
    Pop-Location
}
