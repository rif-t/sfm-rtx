# sfm-native-loader

A 32-bit (`x86`) native bootstrap loader for **Source Filmmaker (`sfm.exe`)**, modeled directly on the architecture of **[SheepyLord/Gmod-Workshop-RTX-Remix](https://github.com/SheepyLord/Gmod-Workshop-RTX-Remix)** (`loader/proxy/forwarder.cpp`, ADR 0004, ADR 0009, ADR 0324).

## How it maps GMod's loader design to Source Filmmaker

| Concept | GMod (`Gmod-Workshop-RTX-Remix`) | SFM (`sfm-native-loader`) |
|---|---|---|
| Architecture | 64-bit (`bin\win64\`) | 32-bit (`game\bin\`) |
| Proxy entry point | `winmm.dll` / `wsock32.dll` (thin forwarder) | `wsock32.dll` (thin forwarder of `SysWOW64\wsock32.dll`, 75 x86 exports) |
| Why `wsock32.dll`? | `gmod.exe` & `launcher.dll` import it | SFM's `sfm.exe` only imports `KERNEL32`/`USER32`, while `game\bin\launcher.dll` statically imports `WSOCK32.dll` (not a KnownDLL) |
| Loader DLL | `winmm.dll` (`NativeLoaderLauncherRoute`) | `sfm_native_loader.dll` (`NativeLoaderLauncherRoute`) |
| Hook timing | `LauncherMain` (outside loader lock) | `launcher.dll!LauncherMain` EAT hook (before `engine.dll` / `shaderapidx9.dll` load) |
| Runtime isolation | `native-loader\packages\<id>\<ver>\` | `native-loader\packages\<id>\<ver>\` (never overwrites existing `game\bin\d3d9.dll` or `d3d9_vlk.dll`) |
| Off switches | `-nonativeloader`, `-nortx`, `config.json` | `-nonativeloader`, `-nortx`, `-rtx`, `SFM_NATIVE_LOADER_DISABLE=1`, `config.json` |
| Backends | RTX Remix `d3d9.dll` preload | **`d3d9-preload`** (RTX Remix / `NvRemixBridge` / DXVK) and **`shaderapi-preload`** (`sambow23/SourcePT` / OpenRemix `x86`) |

## Build (Windows, MSVC x86)

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1 -Config Release -RunTests
```

Outputs are placed in `build-x86\dist\`:
- `game\bin\wsock32.dll` (thin forwarder)
- `game\bin\sfm_native_loader.dll` (loader + hook + transactional runtime activator)
- `game\native-loader\config.json` (default config)
- `sfm-nlctl.exe` (CLI manager)

## Install & Usage

```powershell
# Inspect your SFM install without changing anything
.\build-x86\dist\sfm-nlctl.exe status "D:\SteamLibrary\steamapps\common\SourceFilmmaker\game"

# Install wsock32.dll + sfm_native_loader.dll + default config.json (keeps existing d3d9.dll / d3d9_vlk.dll!)
.\build-x86\dist\sfm-nlctl.exe install "D:\SteamLibrary\steamapps\common\SourceFilmmaker\game"

# Package a 32-bit runtime folder (generates manifest.json with SHA-256 hashes)
# For RTX Remix (32-bit NvRemixBridge d3d9.dll + .trex folder):
.\build-x86\dist\sfm-nlctl.exe pack "<sfm>\game\native-loader\packages\remix\1.0.0" remix 1.0.0 d3d9-preload d3d9.dll runtime

# Or for SourcePT / OpenRemix (x86 shaderapidx9.dll + openremix folder):
.\build-x86\dist\sfm-nlctl.exe pack "<sfm>\game\native-loader\packages\sourcept\0.1.0" sourcept 0.1.0 shaderapi-preload shaderapidx9.dll runtime

# Activate a package
.\build-x86\dist\sfm-nlctl.exe use "D:\SteamLibrary\steamapps\common\SourceFilmmaker\game" remix/1.0.0 d3d9-preload

# Toggle off/on or uninstall cleanly
.\build-x86\dist\sfm-nlctl.exe off "D:\SteamLibrary\steamapps\common\SourceFilmmaker\game"
.\build-x86\dist\sfm-nlctl.exe on "D:\SteamLibrary\steamapps\common\SourceFilmmaker\game"
.\build-x86\dist\sfm-nlctl.exe uninstall "D:\SteamLibrary\steamapps\common\SourceFilmmaker\game"
```

### Launch flags
- `-nonativeloader` — skips the loader completely (or set `SFM_NATIVE_LOADER_DISABLE=1`).
- `-nortx` — runs stock SFM (your existing `d3d9.dll` / ReShade / DXVK stays active).
- `-rtx` — forces RTX activation on for that launch.
- `-sfmbackend d3d9-preload` or `-sfmbackend shaderapi-preload` — overrides backend for that launch.

Logs are written to `<sfm>\game\native-loader\sfm-loader.log`.

## Regenerating `wsock32` exports

```powershell
python tools\generate_exports_x86.py --name wsock32
```

## Notes & Current Scope
- This is the **bootstrap loader, proxy forwarder, manifest verifier, and CLI** — it does not bundle NVIDIA RTX Remix or SourcePT binaries (you supply those as packages under `native-loader\packages\`).
- `sfm.exe` is 32-bit, so packages **must** be `x86` (e.g., 32-bit `NvRemixBridge` `d3d9.dll` with its `.trex\` host, or `x86` `SourcePT`/`OpenRemix`).
- Live SFM rendering quirks (Qt viewport behavior, flexes, volumetrics, movie export) are handled by the runtime backend you load (`SourcePT` / Remix config), not the loader itself.
