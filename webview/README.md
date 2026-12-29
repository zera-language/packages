# Zera WebView Package (`webview`)

Comprehensive cross-platform desktop WebView framework for **Zera**, powered by Microsoft Edge **WebView2** on Windows, **WebKitGTK** on Linux, and **WebKit/Cocoa** on macOS.

## Installation & Build

```bash
zpm install webview
```

Or build locally:

```bash
cd webview
make
```

## Quick Start

```zera
import webview

let app = webview.createWindow({
    "title": "Hello Zera",
    "width": 900,
    "height": 600,
    "darkMode": True
})

app.window.bridge.expose("greet", fn(name):
    return "Hello ${name} from Zera ${webview.version()}!"
end)

app.onReady(fn():
    app.window.setHtml(`
        <html>
          <body style="font-family:sans-serif;padding:32px;background:#0f172a;color:#f8fafc">
            <h1 id="out">Ready</h1>
            <button onclick="run()">Greet</button>
            <script>
              async function run() {
                document.getElementById("out").textContent = await zera.call("greet", "World");
              }
            </script>
          </body>
        </html>
    `)
end)

app.run()
```

## Async Event Loop Integration (`asyncio`)

Use `await app.runAsync()` to drive the native UI pump alongside Zera's `asyncio` timers and background tasks:

```zera
import asyncio
import webview

let app = webview.createWindow({ "title": "Async UI" })

async fn main():
    app.onReady(fn():
        app.window.setHtml("<h1>Running with asyncio!</h1>")
    end)
    await app.runAsync()
end

asyncio.run(main)
```

## Public API Summary

- **App (`webview.createWindow(options)`)**: `window`, `bridge`, `createWindow()`, `windows()`, `onReady()`, `onBeforeQuit()`, `onAllClosed()`, `onError()`, `run()`, `runAsync()`, `tick()`, `quit()`.
- **Window**: `setTitle/title`, `setSize/size`, `setPosition/position`, `center`, `minimize`, `maximize`, `restore`, `show`, `hide`, `focus`, `close`, `isMaximized`, `isMinimized`, `isVisible`, `isFocused`, `isFullscreen`, `isAlwaysOnTop`, `isLoaded`, `isClosed`, `setResizable`, `setMinSize`, `setMaxSize`, `setFullscreen`, `setAlwaysOnTop`, `setOpacity`, `setBackgroundColor`, `setDarkTitleBar`, `setIcon`, `startDragging`, `flash`, `screenSize`, `availableScreenSize`, `setVirtualHost`, `navigate`, `setHtml`, `eval`, `initScript`, `reload`, `goBack`, `goForward`, `canGoBack`, `canGoForward`, `setZoom/zoom`, `openDevTools`, `url`, `setContextMenuEnabled`, `popupMenu`, `setUserAgent`, `clearCache`, `clearCookies`, `print`, `expose`, `emit`, and event hooks (`onClose`, `onMove`, `onResize`, `onFocus`, `onBlur`, `onMaximize`, `onMinimize`, `onRestore`, `onNavigate`, `onTitleChange`, `onLoad`).
- **Bridge (`win.bridge`)**: `expose(name, fn)`, `unexpose(name)`, `on(channel, fn)`, `off(channel)`, `emit(channel, data)`, `callJs(fnName, args)`. Frontend JS exposes `window.zera.call`, `window.zera.invoke`, `window.zera.on`, `window.zera.off`, `window.zera.emit`, `window.zera.startDragging`.
- **Dialogs**: `showMessageBox`, `showOpenFileDialog`, `showSaveFileDialog`, `showOpenFolderDialog`, `showColorPicker`.
- **Menus, Tray & Notifications**: `Menu`, `Tray`, `Notification`, `createMenu()`, `createTray()`, `notify()`, `registerProtocol()`, `unregisterProtocol()`.
