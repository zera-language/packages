# raylib for Zera

Fast, clean, idiomatic **raylib 5.5** bindings for the **Zera Programming Language** covering 2D & 3D graphics, input, collisions, fonts, textures, shaders, models, audio, math, and palettes.

---

## Quick Start

```zera
import raylib as rl

rl.open(800, 450, "Game", 60)
while rl.running():
    rl.begin(rl.DARKBLUE)
    rl.circle(400, 225, 30, rl.GOLD)
    rl.endFrame()
end
rl.close()
```

Or use the one-call managed loop (`rl.run`) which guarantees `rl.close()` on exit or error:

```zera
import raylib as rl

rl.run(800, 450, "Quick App", fn():
    rl.begin(rl.RAYWHITE)
    rl.text("Hello Zera!", 300, 210, 32, rl.DARKBLUE)
    rl.endFrame()
end)
```

---

## Installation

Install directly into your project (`./zera_packages/raylib`) or globally via **Zera Package Manager (`zpm`)**:

```bash
# Local project install
zpm install raylib

# Global install
zpm install -g raylib
```

### Native Requirements

Building `_raylib` links against your system's **raylib 5.5** C library (`-lraylib`) and Zera's shared library (`-lzera`). `zpm install` runs `make` automatically.

---

## Loop & Window Management (`core`)

| Function | Description |
|---|---|
| `rl.open(w, h, title = "Zera", fps = 60)` | Create window and set target FPS |
| `rl.close()` | Close window and unload OpenGL context |
| `rl.running()` | Returns `true` until user closes window or presses exit key |
| `rl.shouldClose()` | Returns `true` when window close is requested |
| `rl.begin(bg = Null)` | Begin frame drawing and optionally clear background to `bg` |
| `rl.endFrame()` | End canvas drawing and swap buffers |
| `rl.clear(color = rl.BLACK)` | Clear framebuffer to `color` |
| `rl.run(w, h, title, frameFn, fps = 60)` | Managed `open` -> `while running()` -> `close` runner |
| `rl.setFPS(fps)` / `rl.getFPS()` | Set target FPS / read current FPS |
| `rl.dt()` / `rl.time()` / `rl.wait(sec)` | Frame delta time, elapsed seconds, sleep |
| `rl.width()` / `rl.height()` | Logical window dimensions |
| `rl.renderWidth()` / `rl.renderHeight()` | Actual HiDPI framebuffer dimensions |
| `rl.setFlags(flags)` / `rl.setLogLevel(lvl)` | Configure window flags & raylib trace logging before `open()` |
| `rl.setTitle(title)` / `rl.setSize(w, h)` / `rl.setPos(x, y)` | Modify window title, size, position |
| `rl.setMinSize(w, h)` / `rl.setMaxSize(w, h)` / `rl.setOpacity(a)` | Constrain window dimensions and opacity |
| `rl.toggleFullscreen()` / `rl.toggleBorderless()` | Toggle fullscreen / borderless windowed mode |
| `rl.maximize()` / `rl.minimize()` / `rl.restore()` | Window state controls |
| `rl.isReady()` / `rl.isResized()` / `rl.isFullscreen()` / `rl.isFocused()` | Query window status |
| `rl.showCursor()` / `rl.hideCursor()` / `rl.enableCursor()` / `rl.disableCursor()` | Cursor visibility & locking |
| `rl.clipboard()` / `rl.setClipboard(txt)` | Read/write system clipboard |
| `rl.screenshot(path)` / `rl.openURL(url)` | Save PNG screenshot / open browser URL |
| `rl.filesDropped()` / `rl.droppedFiles()` | Drag-and-drop file queries |
| `rl.seed(n)` / `rl.rand(lo, hi)` | Seed PRNG and generate inclusive random integer |
| `rl.compress(str)` / `rl.decompress(b64)` | Deflate compression + Base64 encoding |
| `rl.toBase64(str)` / `rl.fromBase64(b64)` / `rl.crc32(str)` | Base64 & CRC32 utilities |

### Camera, Texture & Shader Modes

No nested callbacks required — use clean `begin*()` / `end*()` pairs or camera/render-target methods:

```zera
# 2D Camera
cam2.begin()
rl.rect(100, 100, 40, 40, rl.GOLD)
cam2.endMode()

# 3D Camera
rl.begin3D(cam3)
rl.grid(10, 1.0)
rl.cube([0, 0.5, 0], 1.0, 1.0, 1.0, rl.RED)
rl.end3D()
```

Available mode functions:
- `rl.begin2D(cam)` / `rl.end2D()`
- `rl.begin3D(cam)` / `rl.end3D()`
- `rl.beginTexture(rt)` / `rl.endTexture()`
- `rl.beginShader(shader)` / `rl.endShader()`
- `rl.beginBlend(mode)` / `rl.endBlend()`
- `rl.beginScissor(x, y, w, h)` or `rl.beginScissor(box)` / `rl.endScissor()`

---

## 2D Shapes & Collisions (`shapes`)

All core shape functions accept either flat coordinates **or** `Vec2` / `Rect` / `[x, y, w, h]` values directly in C for maximum performance:

| Function | Signature Forms |
|---|---|
| `rl.pixel` | `pixel(x, y, c = WHITE)` or `pixel(pos, c = WHITE)` |
| `rl.line` | `line(x1, y1, x2, y2, c = WHITE, thick = 1)` or `line(p1, p2, c = WHITE, thick = 1)` |
| `rl.lineStrip` / `rl.bezier` | `lineStrip(points, c)` / `bezier(p1, p2, thick, c)` |
| `rl.circle` / `rl.circleLines` | `circle(x, y, r, c = WHITE)` or `circle(pos, r, c = WHITE)` |
| `rl.circleGradient` | `circleGradient(x, y, r, inner, outer)` |
| `rl.circleSector` / `rl.circleSectorLines` | `circleSector(center, r, startAng, endAng, segs = 16, c = WHITE)` |
| `rl.ellipse` / `rl.ellipseLines` | `ellipse(cx, cy, rx, ry, c = WHITE)` |
| `rl.ring` / `rl.ringLines` | `ring(center, innerR, outerR, startAng, endAng, segs = 16, c = WHITE)` |
| `rl.rect` | `rect(x, y, w, h, c = WHITE, round = 0, segs = 8)` or `rect(box, c = WHITE, round = 0, segs = 8)` |
| `rl.rectLines` | `rectLines(x, y, w, h, c = WHITE, thick = 1, round = 0, segs = 8)` |
| `rl.rectPro` | `rectPro(box, origin, rotation, c = WHITE)` |
| `rl.rectGradientV` / `rl.rectGradientH` | `rectGradientV(x, y, w, h, cTop, cBottom)` or `rectGradientV(box, cTop, cBottom)` |
| `rl.rectGradientEx` | `rectGradientEx(box, tl, bl, tr, br)` |
| `rl.triangle` / `rl.triangleLines` | `triangle(v1, v2, v3, c = WHITE)` |
| `rl.triangleFan` / `rl.triangleStrip` | `triangleFan(points, c)` / `triangleStrip(points, c)` |
| `rl.poly` / `rl.polyLines` | `poly(center, sides, r, rot = 0, c = WHITE)` |
| `rl.spline` | `spline(points, thick = 2, c = WHITE, kind = "catmull")` (`"linear"`, `"basis"`, `"catmull"`, `"quad"`, `"cubic"`) |

### 2D Collision Checks

- `rl.hitRects(r1, r2)` -> `Bool`
- `rl.hitCircles(c1, r1, c2, r2)` -> `Bool`
- `rl.hitCircleRect(center, r, rect)` -> `Bool`
- `rl.hitCircleLine(center, r, p1, p2)` -> `Bool`
- `rl.hitPointRect(pt, rect)` / `rl.hitPointCircle(pt, center, r)`
- `rl.hitPointTriangle(pt, p1, p2, p3)` / `rl.hitPointLine(pt, p1, p2, threshold = 1)`
- `rl.hitPointPoly(pt, points)` -> `Bool`
- `rl.hitLines(a1, a2, b1, b2)` -> `Vec2` or `Null`
- `rl.overlapRect(r1, r2)` -> `Rect`

---

## Input (`input`)

- **Keyboard:** `rl.keyPressed(key)`, `rl.keyDown(key)`, `rl.keyReleased(key)`, `rl.keyUp(key)`, `rl.keyPressedRepeat(key)`, `rl.lastKey()`, `rl.lastChar()`, `rl.setExitKey(key)`
- **Mouse:** `rl.mousePressed(btn = 0)`, `rl.mouseDown(btn = 0)`, `rl.mouseReleased(btn = 0)`, `rl.mouseUp(btn = 0)`, `rl.mouseX()`, `rl.mouseY()`, `rl.mousePos()`, `rl.mouseDelta()`, `rl.setMousePos(x, y)`, `rl.mouseWheel()`, `rl.mouseWheelV()`, `rl.setCursor(cursor)`
- **Gamepad:** `rl.gamepadReady(gp)`, `rl.gamepadName(gp)`, `rl.gamepadPressed(gp, btn)`, `rl.gamepadDown(gp, btn)`, `rl.gamepadReleased(gp, btn)`, `rl.gamepadUp(gp, btn)`, `rl.gamepadAxisCount(gp)`, `rl.gamepadAxis(gp, ax)`, `rl.gamepadVibrate(gp, l, r, sec)`
- **Touch & Gestures:** `rl.touchX()`, `rl.touchY()`, `rl.touchPos(i = 0)`, `rl.touchCount()`, `rl.gestureDetected(g)`, `rl.gesture()`, `rl.gestureDrag()`, `rl.gesturePinch()`

---

## Text & Fonts (`text`)

- `rl.text(msg, x, y, size = 20, color = rl.RAYWHITE)` or `rl.text(msg, pos, size = 20, color = rl.RAYWHITE)`
- `rl.drawFPS(x = 10, y = 10)`
- `rl.measureText(msg, size = 20)` -> `Int`
- `rl.setLineSpacing(spacing)`
- `rl.defaultFont()` / `rl.loadFont(path, size = 0)` -> `Font` (`draw`, `drawPro`, `measure`, `codepoint`, `glyphIndex`, `glyphRect`, `valid`, `unload`)
- Utilities: `rl.toUpper`, `rl.toLower`, `rl.toPascal`, `rl.toSnake`, `rl.toCamel`, `rl.codepointCount`, `rl.codepoints`

---

## Images & Textures (`textures`)

- `Image`: `rl.loadImage(path)`, `rl.imageColor(w, h, c)`, `rl.imageGradientLinear(...)`, `rl.imageGradientRadial(...)`, `rl.imageChecked(...)`, `rl.imageNoise(...)`, `rl.imagePerlin(...)`, `rl.imageCellular(...)`, `rl.imageText(...)`, `rl.imageFromScreen()`
  - Methods: `.copy()`, `.crop(r)`, `.resize(w, h)`, `.flipV()`, `.flipH()`, `.rotate(deg)`, `.blur(r)`, `.tint(c)`, `.invert()`, `.grayscale()`, `.drawPixel(...)`, `.drawCircle(...)`, `.drawRect(...)`, `.drawText(...)`, `.toTexture()`, `.export(path)`, `.unload()`
- `Texture`: `rl.loadTexture(path)` or `rl.textureFromImage(img)`
  - Methods: `.draw(x = 0, y = 0, tint = WHITE, rot = 0, scale = 1)`, `.drawRect(src, pos, tint)`, `.drawPro(src, dst, org, rot, tint)`, `.mipmaps()`, `.filter(mode)`, `.wrap(mode)`, `.toImage()`, `.width()`, `.height()`, `.valid()`, `.unload()`
- `RenderTexture`: `rl.loadRenderTexture(w, h)`
  - Methods: `.begin()`, `.endMode()`, `.draw(x = 0, y = 0, tint = WHITE)`, `.drawRect(src, pos, tint)`, `.width()`, `.height()`, `.valid()`, `.unload()`

---

## 3D Shapes, Models & Meshes (`models`)

- `rl.cube(pos, w, h, l, c = WHITE)` or `rl.cube(pos, sizeVec3, c = WHITE)` / `rl.cubeWires(...)`
- `rl.sphere(pos, r = 1, c = WHITE, rings = 0, slices = 0)` / `rl.sphereWires(...)`
- `rl.cylinder(pos, rTop, rBot, h, slices = 16, c = WHITE)` / `rl.capsule(...)` / `rl.plane(center, size2D, c)`
- `rl.line3D(a, b, c)` / `rl.point3D(p, c)` / `rl.circle3D(...)` / `rl.triangle3D(...)` / `rl.ray3D(ray, c)` / `rl.grid(slices = 10, spacing = 1)`
- Meshes: `rl.genMeshPoly`, `rl.genMeshPlane`, `rl.genMeshCube`, `rl.genMeshSphere`, `rl.genMeshHemiSphere`, `rl.genMeshCylinder`, `rl.genMeshCone`, `rl.genMeshTorus`, `rl.genMeshKnot`, `rl.genMeshHeightmap`, `rl.genMeshCubicmap` -> `Mesh` (`.toModel()`, `.draw(mat, transform)`, `.bbox()`, `.upload()`, `.export()`, `.unload()`)
- Models & Materials: `rl.loadModel(path)`, `rl.loadModelFromMesh(mesh)`, `rl.loadMaterialDefault()`, `rl.loadAnimations(path)`
- 3D Collisions & Raycasts: `rl.hitSpheres`, `rl.hitBoxes`, `rl.hitBoxSphere`, `rl.raySphere`, `rl.rayBox`, `rl.rayMesh`, `rl.rayTriangle`, `rl.rayQuad`

---

## Audio (`audio`)

- `rl.openAudio()` / `rl.closeAudio()` / `rl.audioReady()` / `rl.setVolume(v)` / `rl.volume()`
- `rl.loadWave(path)` -> `Wave` (`.copy()`, `.crop()`, `.format()`, `.info()`, `.toSound()`, `.export()`, `.unload()`)
- `rl.loadSound(path)` / `rl.loadSoundFromWave(wave)` -> `Sound` (`.play()`, `.stop()`, `.pause()`, `.resume()`, `.playing()`, `.setVolume()`, `.setPitch()`, `.setPan()`, `.alias()`, `.unload()`)
- `rl.loadMusic(path)` -> `Music` (`.play()`, `.update()`, `.stop()`, `.pause()`, `.resume()`, `.seek(sec)`, `.playing()`, `.setLoop(bool)`, `.length()`, `.played()`, `.unload()`)
- `rl.loadAudioStream(sampleRate = 44100, sampleSize = 16, channels = 1)` -> `AudioStream`

---

## Colors & Math (`colors`, `math`)

- **Palette Constants:** `LIGHTGRAY`, `GRAY`, `DARKGRAY`, `YELLOW`, `GOLD`, `ORANGE`, `PINK`, `RED`, `MAROON`, `GREEN`, `LIME`, `DARKGREEN`, `SKYBLUE`, `BLUE`, `DARKBLUE`, `PURPLE`, `VIOLET`, `DARKPURPLE`, `BEIGE`, `BROWN`, `DARKBROWN`, `WHITE`, `BLACK`, `BLANK`, `MAGENTA`, `RAYWHITE`
- **Fast Helpers:** `rl.rgba(r, g, b, a = 255)`, `rl.rgb(r, g, b)`, `rl.fade(color, alpha)`, `rl.colorLerp(c1, c2, t)`, `rl.colorToHSV(c)`, `rl.colorFromHSV(h, s, v)`, `rl.colorsEqual(c1, c2)`
- **Math Types & Factories:** `rl.vec2(x, y)`, `rl.vec3(x, y, z)`, `rl.vec4(x, y, z, w)`, `rl.box(x, y, w, h)` (`Rect`), `rl.ray(origin, dir)`, `rl.bbox(min, max)`, `rl.cam2D(target, offset, rot, zoom)`, `rl.cam3D(pos, target, up, fovy, proj)`, `rl.npatch(src, l, t, r, b, layout)`

---

## Running Examples & Tests

Run any bundled example directly once `raylib` is installed in `zera_packages/`:

```bash
zera zera_packages/raylib/examples/raylib_demo.zera
zera zera_packages/raylib/examples/raylib_games/snake/snake.zera
zera zera_packages/raylib/examples/raylib_games/arkanoid/arkanoid.zera
zera zera_packages/raylib/examples/raylib_games/tetris/tetris.zera
zera zera_packages/raylib/examples/raylib_games/floppy/floppy.zera
zera zera_packages/raylib/examples/raylib_games/minesweeper/minesweeper.zera
zera zera_packages/raylib/examples/raylib_games/game_of_life/game_of_life.zera
```

Run the automated test suite (with hidden window flags):

```bash
zera test_raylib.zera
```
