# Slinky — OneClient Fabric fork

Windows x64 source snapshot of Slinky v1.0.0 for Minecraft 1.8.9, including OneClient Fabric compatibility.

See [CHANGELOG.md](CHANGELOG.md) for every change from the original OneClient fork baseline to this release.

## Features

- Calamus mappings for the OneClient 1.8.9 runtime.
- Pylon mouse input and camera rotation compatibility.
- Vape v4 and Raven B4 ClickGUI styles.
- Sigma, Myau, and default notification styles, including notification sounds.
- Myau and Raven Target HUD styles; Myau and Raven Mod Overlay styles.
- Raven Player ESP and the Bed Plates module.
- Slinky and Raven B4 Auto Block styles.
- A persistent module priority system.
- Typed slider values and GUI framebuffer fixes.
- Safer repeated injection through a retransform guard and per-injection Java class loaders.
- Configuration persistence.
- A standalone injector with an embedded client DLL and automatic process detection.
- Normal Windows UAC elevation when Minecraft runs with higher permissions.

## Build

Requirements: Windows x64, PowerShell 7, and LLVM-MinGW. The verified toolchain is `llvm-mingw-20261117-ucrt-x86_64` with Clang 23.

Extract or clone this repository, then run:

```powershell
pwsh -File .\build.ps1 -ToolBin "C:\path\to\llvm-mingw\bin"
```

The result is **`build\Slinky.exe`**, containing the native client DLL. It can be copied on its own. The intermediate DLL is written to `build\native\SlinkyNative.dll`.

The root PowerShell script is the verified build entry point. It compiles the native client, builds the injector, and embeds the DLL as resource 200. The native CMake files are also included for development.

## Run

Start Minecraft 1.8.9, then open `Slinky.exe`. Approve the Windows administrator prompt if Minecraft requires matching permissions.

## Source layout

| Path | Contents |
| --- | --- |
| `src/engine/` | JNI, mappings, GUI, hooks, and client infrastructure |
| `src/logic/` | Module implementations and descriptors |
| `src/platform/` | Windows and rendering support |
| `src/data/` | Assembly data and tables |
| `include/` | Native headers |
| `injector/` | Standalone executable, process detection, and terminal UI |
| `camera-hooks/`, `pylon-input/`, `targethud/` | Java helper sources and regeneration scripts |
| `third_party/` | Bundled native dependencies and their existing notices |

Generated mappings and Java helper byte arrays are checked in, so the native build does not require Java. See [BUILDING.md](BUILDING.md) to regenerate helpers after editing them.

The `view-options/` directory retains historical helper source. Its FOV and boss-bar modules are excluded from the current native build.

## Release contents

The GitHub release provides `Slinky.exe` as a standalone download and a source ZIP containing this README, the complete source tree, build scripts, tests, and third-party notices. Build output and local configuration are excluded from the source archive.

## Verification and notices

The v1.0.0 executable was rebuilt from this source tree. The slider harness covers dragging, Ctrl+click typing, scaled values, and stuck-modifier cases. No in-game verification was performed for this release build.

The Raven Player ESP held-item outline can mismatch when Argentum's Entity Instancing is enabled; see [CHANGELOG.md](CHANGELOG.md) for details.

Source credits and local deviations for the ported UI packs are documented in [targethud/NOTICE.txt](targethud/NOTICE.txt). Existing third-party license files and notices are retained, including [NanoVG's license](third_party/nanovg/LICENSE.txt).
