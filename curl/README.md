# Zera `curl` Package

High-performance HTTP/HTTPS client for Zera powered by **libcurl** and **`curl_multi`**, integrated directly into Zera's `asyncio` Event Loop via `zera_loopAddHook` and `Future`.

## Features

- **True Async Concurrency**: Powered by `curl_multi` + `curl_multi_wait` so multiple requests execute concurrently with `asyncio.gather(...)` and zero busy-CPU polling.
- **Sync & Async Support**: Use `await curl.get(...)` inside `async` functions or `curl.fetchSync(...)` in synchronous scripts.
- **Rich Ergonomic API**: `get`, `post`, `put`, `patch`, `delete`, `head`, `request`, `download` (direct streaming to disk), `encodeQuery`, and `Session` (persistent `baseUrl`, default headers, bearer auth).
- **Secure Defaults**: TLS peer & host verification enabled by default (`insecure: True` opt-out), redirect cap (`maxRedirects`), response size cap (`maxBytes`), and timeout guards.

## Quick Start

```zera
import curl
import asyncio

async fn main():
    let res = await curl.get("https://httpbin.org/get", {
        "params": { "lang": "zera" },
        "timeoutMs": 5000
    })
    print("Status:", res.status, "Time:", res.elapsedMs)
    print(res.json())
end

asyncio.run(main())
```
