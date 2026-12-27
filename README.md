# Zera Official Packages

Official native and Zera packages for the **Zera Programming Language**.

## Packages

- [`raylib/`](raylib/) — Modular [raylib](https://www.raylib.com/) 5.5 binding for 2D/3D graphics, input, audio, text, shapes, and models, including [`raylib/zpm.json`](raylib/zpm.json) and 6 complete games plus a 3D showcase under [`raylib/examples/`](raylib/examples/).

## Package Manifest (`zpm.json`)

Every package in this repository includes a `zpm.json` manifest defining package metadata (`name`, `version`, `license`, `author`, `repository`), runtime compatibility (`zera.version`, `zera.apiVersion`), Zera module entrypoint (`entry`, `modules`), dependencies (`dependencies`, `stdlibDependencies`), and optional native C plugin build targets (`native.plugin`, `native.sources`, `native.systemLibraries`, `native.build`) for Zera Package Manager (`zpm`).

## Building (`raylib`)

Ensure [Zera](https://github.com/zera-language/zera) is built in a sibling `../zera` directory (or pass `ZERA_ROOT=/path/to/zera`):

```bash
make -C raylib
```

## Running Examples

Point `ZERA_PACKAGES_PATH` at this directory when running examples with the `zera` CLI:

```powershell
$env:ZERA_PACKAGES_PATH = (Get-Location).Path
..\zera\build\bin\zera.exe .\raylib\examples\raylib_demo.zera
```

## Related Repositories

- **Zera Language:** [github.com/zera-language/zera](https://github.com/zera-language/zera)
- **Official Website:** [github.com/zera-language/zera-language](https://github.com/zera-language/zera-language)
- **Editor Extensions:** [github.com/zera-language/editors](https://github.com/zera-language/editors)
