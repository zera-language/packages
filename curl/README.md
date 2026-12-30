# Zera `curl` Package

High-performance async/sync HTTP client package for Zera powered by **libcurl** and **`curl_multi`**, integrated directly into Zera's `asyncio` Event Loop via `zera_loopAddHook` and `Future`.

## Architecture

- `init.zera` — Clean public API barrel (`DEFAULT_*`, `RequestError`, `HttpError`, `Response`, `BaseClient`, `Session`, verbs & concurrency helpers).
- `lib/errors.zera` — Default constants & `RequestError` (`ValueError`), `HttpError` (`RuntimeError`).
- `lib/utils.zera` — `mergeMaps`, `encodeQuery`, `validateUrl`, `joinUrl`, JSON/form payload encoding & `prepareRequest`.
- `lib/response.zera` — `Response` class with lazy cached `.json()`, `.text()`, case-insensitive `.header()`, `.category()`, `.isRedirect()` / `.isClientError()` / `.isServerError()`, `.saveTo()`, and `.raiseForStatus()`.
- `lib/client.zera` — `request`, `fetchSync`, `get`, `post`, `put`, `patch`, `delete`, `del`, `head`, `options`, `download`, `batch`, `allSettled`, `race`, `withTimeout`, automatic `retries` (`429`/`5xx` + network errors), and `version`.
- `lib/session.zera` — `BaseClient` (`use(interceptor)`) & `Session` (`baseUrl`, persistent defaults & interceptors).
- `src/curl_internal.h` & `src/_curl.c` — Pure C99 buffer/header primitives and `curl_multi` VM bindings.

## Quick Start

```zera
import curl
import asyncio

async fn main():
    let api = new curl.Session({
        "baseUrl": "https://httpbin.org",
        "retries": 2,
        "timeoutMs": 8000
    })

    let res = await api.get("/get", { "params": { "lang": "zera" } })
    print(res.status, res.category(), res.elapsedMs)
    print(res.json())
end

asyncio.run(main())
```

## Examples & Testing

- Examples: `examples/01_rest_session_cli.zera`, `examples/02_parallel_fetcher.zera`, `examples/03_streaming_downloader.zera`
- Run full C native + Zera unit + HTTP integration suite:
  ```powershell
  make test-native
  powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1
  ```
