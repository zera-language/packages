# Zera `webview` Package

Desktop WebView framework for Zera featuring deep `async` / `await` Event Loop integration, bidirectional JavaScript IPC, native OS dialogs, declarative menus, and system tray support.

- **Beginner Bilingual Website (Arabic & English):** [`docs/index.html`](docs/index.html) ([GitHub Pages](https://zera-language.github.io/packages/webview/))

## Screenshots (Captured via `win.screenshot`)

| QuickNotes (`examples/01_quick_notes.zera`) | API Interceptor Studio (`examples/03_http_studio.zera`) |
| :---: | :---: |
| ![Zera QuickNotes](docs/assets/quick_notes.png) | ![Zera API Studio](docs/assets/api_studio.png) |

## Platform Support

| Platform | Engine / UI Backend | Support Level |
| :--- | :--- | :--- |
| **Windows** | Microsoft Edge **WebView2** (COM) + Win32 | Full desktop feature set (verified live: `onRequest`, `serveFolder`, screenshots, PDF export, cookies, drag-and-drop, native tray/menus, frameless Aero Snap, iframe IPC isolation, folder watcher) |
| **Linux** | **WebKitGTK** (`webkit2gtk-4.1` / `4.0`) + **GTK3** | Modular backend (`wv_backend_linux.cpp`): window lifecycle, `eval`/`callAsync`, `trustedOrigins` + iframe isolation, `zera://` custom URI scheme (`serveFolder`/`onRequest`), Cairo PNG screenshot, PDF print, cookies, `inotify` `watchFolder`, GTK menus/dialogs |
| **macOS** | **WKWebView** + **Cocoa AppKit** (`wv_backend_mac.mm`) | Native Objective-C++ Cocoa backend: `NSWindow`, `WKNavigationDelegate`, iframe isolation, `loadFileURL` folder serving, snapshot/PDF, `WKHTTPCookieStore`, `kqueue` `watchFolder`, native `NSAlert`/`NSOpenPanel`/`NSMenu`/`NSStatusItem` tray |
| **Android** | *Not supported* | Desktop-only native shared library (`_webview.dll` / `_webview.so` / `_webview.dylib`) — mobile Android JNI/Activity WebView bindings are not included |

## Architecture

- `init.zera` — Public API barrel (`DEFAULT_*`, `WebViewError`, `WindowClosedError`, `SecurityError`, `WebSurface`, `Window`, `Menu`, `Tray`, `buildMenu`, `open`, `windows`, `get`, OS dialogs & notifications).
- `lib/errors.zera` — Dimension/zoom constants & exception hierarchy (`WebViewError`, `WindowClosedError`, `SecurityError`).
- `lib/utils.zera` — Runtime JSON helpers, `mergeMaps`, `copyAllowedKeys`, validated file/dir checks (`fs`/`dir`/`path`), and arg application.
- `lib/surface.zera` — `WebSurface` base class managing navigation, `serveFolder`, `injectCss`, settings, screenshots, PDF export, cookies, safe IPC (`bind`/`expose`/`call`/`callAsync`/`emit`/`on`), and security policies (`trustedOrigins`, `allowedUrls`, `blockExternal`, `safeErrors`).
- `lib/window.zera` — `Window of WebSurface` desktop chrome, lifecycle (`ready`, `show`, `hide`, `close`, `runAsync`), geometry, appearance, live `watchFolder`, window-owned `alert`/`confirm`, and active window registry.
- `lib/os_ui.zera` — `Menu`, `buildMenu(items)`, `Tray`, OS file/folder/color/message dialogs, `notify`, `requestSingleInstance`, and `focusWindow`.
- `src/` — Modular C++14 / Objective-C++ core: `wv_backend.h`, `wv_backend_win.cpp`, `wv_backend_linux.cpp`, `wv_backend_mac.mm`, `wv_window.cpp`, `wv_os_ui.cpp`, `wv_runtime.cpp`, `wv_security.h`, `_webview.cpp`.

## Quick Start

```zera
import webview
import asyncio

async fn main():
    let win = new webview.Window({
        "title": "My Zera App",
        "width": 860,
        "height": 580,
        "darkMode": True,
        "html": "<h1>Hello from Zera</h1>"
    })
    await win.runAsync()
end

asyncio.run(main())
```

## Examples & Testing

- Examples: `examples/01_quick_notes.zera`, `examples/02_system_monitor_tray.zera`, `examples/03_http_studio.zera`, `examples/04_drop_asset_viewer.zera`
- Run full C++ native + Zera unit + WebView2 E2E suite:
  ```powershell
  make test-native
  powershell -ExecutionPolicy Bypass -File tests\run_tests.ps1
  ```
