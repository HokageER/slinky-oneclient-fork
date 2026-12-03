# Slinky — OneClient Fabric fork

Windows x64 source snapshot of the current Slinky fork for Minecraft 1.8.9, including OneClient Fabric compatibility.

## Features

- Calamus mappings for the OneClient 1.8.9 runtime.
- Pylon mouse input and camera rotation compatibility.
- Target HUD and nametag fixes.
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

## Upload to GitHub

Extract the source ZIP and upload the contents of this directory to your repository. Keep `README.md`, `build.ps1`, `src/`, and `include/` at the repository root. Build output is excluded by `.gitignore`; attach compiled executables to a GitHub release separately.

## Verification and notices

The repository layout was built successfully with the toolchain above. The client DLL was verified inside the resulting executable. This is a snapshot of the locally modified fork; existing third-party license files and notices are retained, including [NanoVG's license](third_party/nanovg/LICENSE.txt).
