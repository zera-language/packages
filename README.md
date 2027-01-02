# Zera Official Packages & Registry

Official package repository and registry index (`index.json`) for the **Zera Programming Language**, managed with **Zera Package Manager (`zpm`)**.

- **Official Website & Packages Catalog:** [zera-language.github.io/packages](https://zera-language.github.io/packages)
- **Language Repository:** [github.com/zera-language/zera](https://github.com/zera-language/zera)

---

## Included Packages

| Package | Version | Type | Description |
| :--- | :--- | :--- | :--- |
| [`raylib/`](raylib/) | `1.0.0` | Native C + Zera | Modular [raylib](https://www.raylib.com/) 5.5 binding for 2D/3D graphics, input, audio, text, shapes, and models, including 6 complete games and a 3D showcase under [`raylib/examples/`](raylib/examples/). |
| [`webview/`](webview/) | `1.1.0` | Native C++/ObjC++ + Zera | Desktop WebView framework (`WebView2` / `WebKitGTK` / `WKWebView`) with `async/await` event loop integration, sandboxed IPC, OS dialogs/menus/tray, and [Bilingual Guide (AR/EN)](docs/webview/index.html) under [`webview/docs/`](webview/docs/index.html). |

---

## Using Zera Package Manager (`zpm`)

`zpm` ships with Zera under `build/bin/` after building Zera (`make` or `make env` to add `zera` and `zpm` to your OS `PATH`).

### 1. Local Project Workflow (`./zera_packages/`)

Without `-g`, `zpm` installs packages into `./zera_packages/` inside your project and manages `zpm.json` + `zpm.lock`:

```bash
zpm init my-app           # Create zpm.json in the current directory
zpm search                # Search available packages from index.json
zpm install raylib        # Download ONLY raylib, resolve deps, and build native code
zpm list                  # List installed local packages ([pure], [ready], [needs build])
zpm build                 # Verify dependencies and rebuild native targets
zpm clean                 # Remove compiled native outputs
zpm update [pkg]          # Update and rebuild installed packages
zpm remove raylib         # Uninstall from zera_packages/ and zpm.json
```

Use the installed package directly in Zera — `./zera_packages/` is resolved automatically:

```zera
import raylib
from raylib import *
```

### 2. Global Packages (`-g` / `--global`)

Pass `-g` (or `--global`) to install and manage packages globally inside `ZERA_PACKAGES_PATH` (or `<ZERA_HOME>/packages/`):

```bash
zpm install -g raylib     # Install & build globally (does not touch local zpm.json)
zpm list -g               # List global packages
zpm build -g [pkg]        # Verify deps and rebuild global packages
zpm clean -g [pkg]        # Clean global native outputs
zpm update -g [pkg]       # Update global packages
zpm remove -g raylib      # Uninstall from the global store
```

> **Resolution Precedence:** When Zera executes `import <pkg>`, it checks `stdlib/` → local `./zera_packages/` → `ZERA_PACKAGES_PATH` / `<ZERA_HOME>/packages/`. Local project packages always override global installs.

### 3. Build Dependency Enforcement

When running `zpm build`, `zpm` checks all declared `dependencies` first:
- Any missing or unbuilt dependency is resolved, installed, and built **before** compiling the target.
- If any dependency cannot be found in the registry, causes a version conflict, or fails compatibility checks, `zpm build` aborts cleanly without building broken artifacts.

---

## Creating & Building Zera Packages

Zera supports two package styles:

1. **Pure Zera Packages:** Written solely in `.zera` files (`zpm.json` + `init.zera`). Omit the `"build"` section — no compiler is needed.
2. **Native C Dynamic-Library Packages:** Pair C99 code compiled into a shared library (`.dll` / `.so` / `.dylib`) with a clean Zera wrapper in `init.zera`.

### Package Directory Layout

```text
my_pkg/
  zpm.json          # Package metadata, zera constraint, optional build, dependencies
  init.zera         # Entrypoint imported by `import my_pkg`
  helpers.zera      # Optional submodules (`import "./helpers.zera"`)
  Makefile          # Native packages only: builds shared library
  src/
    _my_pkg.c       # Native packages only: C99 plugin using include/zera.h
```

### Writing a Native Dynamic Library (`include/zera.h`)

Native plugins include `"zera.h"` and export `zera_plugin_init(zeraVM* vm, zeraObjModule* mod)` with `ZERA_EXPORT`:

- **Entrypoint & Exports:** `ZERA_EXPORT bool zera_plugin_init(zeraVM* vm, zeraObjModule* mod)` registers functions (`arity >= 0` exact or `-1` variadic) and constants using `zeraModuleEntry`, `ZERA_MODULE_FN(name, fn, arity)`, `ZERA_MODULE_VAL(name, val)`, and `zera_moduleExportEntries(...)`.
- **Function Signature:** `bool fn(zeraVM* vm, int argCount, zeraValue* args, zeraValue* out)` returns `true` on success (`*out = ...`) or `false` after `zera_throwError(vm, kind, fmt, ...)`.
- **Type Checks & Accessors:** `zera_isNull`, `zera_isBool`, `zera_isInt`, `zera_isNumber`, `zera_isString`, `zera_isArray`, `zera_isMap`, `zera_isHandle`, along with `zera_asInt`, `zera_tryAsInt`, `zera_asNumber`, `zera_asCString`, and `zera_asHandleData`.
- **Constructors & GC Safety:** `zera_valNull()`, `zera_valBool()`, `zera_valInt(vm, i64)`, `zera_valNumber(d)`, `zera_valCString(vm, s)`, `zera_valHandle(vm, ptr, tag, finalizerFn)`. Protect heap values across allocations with `zera_push(vm, v)` / `zera_pop(vm)` or `zera_pinValue(vm, v)`.

```c
#include "zera.h"

static bool pkg_double(zeraVM* vm, int argc, zeraValue* args, zeraValue* out) {
    (void)argc;
    if (!zera_isInt(args[0])) {
        return zera_throwError(vm, ZERA_ERR_TYPE, "Expected an Int argument.");
    }
    *out = zera_valInt(vm, zera_asInt(args[0]) * 2);
    return true;
}

ZERA_EXPORT bool zera_plugin_init(zeraVM* vm, zeraObjModule* mod) {
    const zeraModuleEntry entries[] = {
        ZERA_MODULE_FN("doubleInt", pkg_double, 1),
    };
    return zera_moduleExportEntries(vm, mod, entries, 1);
}
```

Import the compiled shared library cleanly inside `init.zera` (Zera appends `.dll`, `.so`, or `.dylib` automatically):

```zera
import "./_my_pkg" as _native

let doubleInt = _native.doubleInt
```

### Cross-Platform `Makefile`

During `zpm install` and `zpm build`, `zpm` exports `ZERA_HOME`, `ZERA_INCLUDE_DIR`, and `ZERA_LIB_DIR` automatically:

```makefile
CC       = gcc
ZERA_INC ?= $(ZERA_INCLUDE_DIR)
ZERA_LIB ?= $(ZERA_LIB_DIR)
CFLAGS   = -Wall -Wextra -std=c99 -O2 -DZERA_SHARED -I"$(ZERA_INC)"

ifeq ($(OS),Windows_NT)
  OUT     = _my_pkg.dll
  LDFLAGS = -L"$(ZERA_LIB)" -lzera -lm
  RM_OUT  = @if exist $(OUT) del /f /q $(OUT)
else
  CFLAGS += -fPIC
  ifeq ($(shell uname -s),Darwin)
    OUT     = _my_pkg.dylib
    LDFLAGS = -L"$(ZERA_LIB)" -lzera -lm -Wl,-rpath,"$(ZERA_LIB)"
  else
    OUT     = _my_pkg.so
    LDFLAGS = -L"$(ZERA_LIB)" -lzera -lm -Wl,-rpath,'$(ZERA_LIB)'
  endif
  RM_OUT = @rm -f $(OUT)
endif

all: $(OUT)

$(OUT): src/_my_pkg.c
	$(CC) -shared $(CFLAGS) $^ -o $@ $(LDFLAGS)

clean:
	$(RM_OUT)
```

### Package Manifest (`zpm.json`)

```json
{
  "name": "my_pkg",
  "version": "1.0.0",
  "description": "Short package description.",
  "author": {
    "name": "Your Name",
    "email": "you@example.com"
  },
  "license": "MIT",
  "repository": {
    "type": "git",
    "url": "https://github.com/your-user/my_pkg.git"
  },
  "homepage": "https://zera-language.github.io",
  "documentation": "https://zera-language.github.io/packages/my_pkg",
  "zera": {
    "version": ">=1.0.0"
  },
  "build": {
    "command": "make",
    "clean": "make clean",
    "output": {
      "windows": "_my_pkg.dll",
      "linux": "_my_pkg.so",
      "macos": "_my_pkg.dylib"
    }
  },
  "dependencies": {}
}
```

### Testing Locally & Publishing

```bash
# Validate manifest & build inside the package folder
zpm validate .
zpm build .

# Test installing into a clean project from a local directory registry
ZERA_REGISTRY_URL=/path/to/local-packages zpm install my_pkg

# Or install directly from any Git URL
zpm install https://github.com/your-user/my_pkg.git
```

To publish a package to this official repository:
1. Add your package directory (`<name>/zpm.json`, Zera/C sources, `Makefile` if native, and examples) and open a Pull Request against `main`.
2. On merge, [`.github/workflows/index.yml`](.github/workflows/index.yml) runs `scripts/generate-index.mjs` to update [`index.json`](index.json) automatically, and the website catalog syncs from `zpm.json`.

---

## Related Repositories

- **Zera Language:** [github.com/zera-language/zera](https://github.com/zera-language/zera)
- **Official Website & Docs:** [zera-language.github.io](https://zera-language.github.io/) ([source](https://github.com/zera-language/zera-language.github.io))
- **Editor Extensions:** [github.com/zera-language/editors](https://github.com/zera-language/editors)
