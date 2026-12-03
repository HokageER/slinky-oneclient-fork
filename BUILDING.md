# Build details

## Native client and standalone executable

Use PowerShell 7:

```powershell
pwsh -File .\build.ps1 -ToolBin "C:\path\to\llvm-mingw\bin"
```

`-ToolBin` must point at the toolchain's `bin` directory. The script uses `clang-23.exe`, `llvm-dlltool.exe`, `ld.lld.exe`, `x86_64-w64-mingw32-clang++.exe`, and `x86_64-w64-mingw32-windres.exe`. It creates import libraries from the checked-in `.def` files and builds without a separate Windows SDK.

Outputs:

- `build/Slinky.exe`: standalone injector with embedded DLL.
- `build/native/SlinkyNative.dll`: intermediate native client.
- `build/native/objects/` and `build/native/imports/`: generated objects and import libraries.

## Regenerate Java helpers

The checked-in `.inc` payloads are used directly by the native build. Only regenerate them when editing the corresponding Java sources. Use a JDK supporting `javac --release 8` (JDK 17 or later).

### Pylon input

```powershell
pwsh -File .\pylon-input\build.ps1 -JavaHome "C:\path\to\jdk"
```

### Camera hooks

Supply ASM core and ASM tree JARs, separated by a semicolon. The current helper was built against ASM 9.10.1.

```powershell
pwsh -File .\camera-hooks\build.ps1 -JavaHome "C:\path\to\jdk" -AsmClassPath "C:\libs\asm-9.10.1.jar;C:\libs\asm-tree-9.10.1.jar"
```

### Target HUD

Supply the LWJGL API JAR required by the Java sources. The existing helper used LWJGL 2.9.4-nightly-20150209.

```powershell
pwsh -File .\targethud\build.ps1 -JavaHome "C:\path\to\jdk" -LwjglClassPath "C:\libs\lwjgl.jar"
```

After regenerating any helper, run the root native build again. Helper scripts write their compiled intermediates under `build/` and update their matching `.inc` file in `src/engine/jni/`.

The historical `view-options/` helper is not part of the current native build. Its regeneration script accepts `-JavaHome` and `-AsmJar` for its original ASM-all dependency; running it does not enable its removed modules.
