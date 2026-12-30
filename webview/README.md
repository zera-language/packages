# Zera `webview` Package

Cross-platform desktop WebView package for Zera featuring native Windows WebView2 (and WebKitGTK / Cocoa WebKit), deep `async` / `await` Event Loop integration, bidirectional JavaScript IPC, request interception, native OS dialogs, menus, and system tray support.

## Features

- **`Window`-first OOP API**: Create windows directly via `new webview.Window(options)` or `webview.open(options)`.
- **Native Zera `async` / `await` Integration**:
  - `await win.ready()` resolves once the WebView engine finishes initialization.
  - `await win.eval(js)` returns parsed Zera values (`Null`, `Bool`, `Int`, `Float`, `String`, `Array`, `Map`) via `Future`.
  - `win.bind(name, fn)` seamlessly supports both synchronous `fn` and `async fn` handlers, propagating Zera exceptions as JS `Promise` rejections.
  - `await win.runAsync()` / `await webview.runAsync()` run cleanly inside `asyncio.run(...)` without busy polling.
- **Bidirectional Event Bus**: `win.emit(event, data)` / `win.on(event, fn)` paired with `window.zera.on(event, fn)` and `window.zera.emit(event, data)` in JavaScript.
- **Request & Navigation Control**: `win.serveFolder(host, folder)`, `win.onRequest(pattern, handler)` returning `{ "status", "contentType", "body" }`, and cancelable `win.onNavigate(fn)`.
- **Full WebView2 Capabilities**: `await win.screenshot(path)`, `await win.printToPdf(path)`, `await win.clearBrowsingData(kind)`, `await win.cookies(url)` / `setCookie` / `deleteCookies`, `setMuted` / `isMuted`, `setStatusBar`, `setAcceleratorKeys`, `userDataFolder`, `onNewWindow`, `onDownload`, and `onPermission`.
- **Security & Safety by Design**: Strict JS identifier validation on `bind`/`unbind` (reserved bridge protection), injection-safe `win.call(fn, ...args)` & `await win.callAsync(fn, ...args)` (blocking `__proto__`/`constructor` paths), `trustedOrigins` policy, `allowedUrls` / `blockExternal`, `safeErrors` redaction, and one-flag `"sandbox": True` hardening.
- **Developer & Desktop Extras**: Native `onFileDrop(fn(paths))` drag-and-drop support, `webview.isAvailable()` / `webview.runtimeInfo()`, `win.watchFolder(dir)` live reload, and Linux WebKitGTK runtime support.
- **Desktop Integration**: `webview.alert`, `webview.confirm`, `webview.messageBox`, `webview.openFile`, `webview.openFiles`, `webview.saveFile`, `webview.pickFolder`, `webview.pickColor`, `webview.Menu`, `webview.Tray`, `webview.notify`, `webview.requestSingleInstance`, `webview.focusWindow`.

## Build

Requires MinGW-w64 `g++` (Windows) or `pkg-config` + `gtk+-3.0` / `webkit2gtk` (Linux) or Xcode Command Line Tools (macOS), alongside Zera's shared library (`libzera`):

```sh
make
```

## Quick Start

```zera
import webview

let win = new webview.Window({
    "title": "My Zera App",
    "width": 800,
    "height": 540,
    "darkMode": True
})

win.setHtml("<h1>Hello from Zera</h1>")
win.run()
```

## Testing

```sh
zera tests/test_unit.zera
zera tests/test_e2e.zera
```
