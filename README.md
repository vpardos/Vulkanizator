<p align="center">
  <img src="resources/icons/vulkanizator.png" alt="Vulkanizator Logo" width="96" height="96" />
</p>

<h1 align="center">Vulkanizator</h1>

<p align="center">
  Lightweight, open-source (GPL-3.0) Windows desktop manager for <strong>DXVK</strong>, <strong>DXVK-gplasync</strong>, <strong>DXVK-Sarek</strong>, <strong>VKD3D-Proton</strong>, and <strong>Zink (Mesa3D)</strong> translation layers.
</p>

<p align="center">
  <a href="https://github.com/vpardos/Vulkanizator/actions/workflows/ci.yml"><img src="https://github.com/vpardos/Vulkanizator/actions/workflows/ci.yml/badge.svg" alt="CI" /></a>
  <a href="https://github.com/vpardos/Vulkanizator/releases/latest"><img src="https://img.shields.io/github/v/release/vpardos/Vulkanizator?include_prereleases" alt="Latest Release" /></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue.svg" alt="License: GPL-3.0" /></a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-0078D4.svg" alt="Platform: Windows x64" />
</p>

---

**Vulkanizator** is built with **C++20 and Qt 6 Widgets** to auto-detect games, inspect their executables and GPU Vulkan driver compatibility, warn about anti-cheat software, and safely **install, update, uninstall, and clean** Vulkan translation layers with automatic backups and rollback.

## Download

Grab the single standalone Windows x64 executable (`Vulkanizator-vX.Y.Z-win64.exe`) from **[GitHub Releases](https://github.com/vpardos/Vulkanizator/releases/latest)** and run it directly — no installation or extra DLLs required. Each release also includes `SHA256SUMS.txt` and a GitHub build provenance attestation.

## Supported Translation Layers

| Layer | Upstream Source | Target APIs | Installed DLLs | Archive Layout |
| --- | --- | --- | --- | --- |
| **DXVK** | [doitsujin/dxvk](https://github.com/doitsujin/dxvk) | DX8, DX9, DX10, DX11 | `d3d8.dll` (2.4+), `d3d9.dll`, `d3d10core.dll`, `d3d11.dll`, `dxgi.dll` | `dxvk-<ver>/x32/`, `x64/` |
| **DXVK-gplasync** | [Ph42oN/dxvk-gplasync](https://gitlab.com/Ph42oN/dxvk-gplasync) | DX8, DX9, DX10, DX11 | Same as DXVK + optional `dxvk.conf` (`dxvk.enableAsync = true`) | `dxvk-gplasync-<ver>/x32/`, `x64/` |
| **DXVK-Sarek** | [pythonlover02/DXVK-Sarek](https://github.com/pythonlover02/DXVK-Sarek) | DX8, DX9, DX10, DX11 (Vulkan 1.1+ GPUs) | `d3d8.dll`, `d3d9.dll`, `d3d10core.dll`, `d3d11.dll`, `dxgi.dll` | `dxvk-sarek-<ver>/x32/`, `x64/` |
| **VKD3D-Proton** | [HansKristian-Work/vkd3d-proton](https://github.com/HansKristian-Work/vkd3d-proton) | DX12 | `d3d12.dll`, `d3d12core.dll` **+ `dxgi.dll` from DXVK** | `vkd3d-proton-<ver>/x86/`, `x64/` |
| **Zink (Mesa3D)** | [pal1000/mesa-dist-win](https://github.com/pal1000/mesa-dist-win/releases) | OpenGL | `opengl32.dll`, `libgallium_wgl.dll` (+ `libglapi.dll` if present) | `x86/`, `x64/` |

> **Note on VKD3D-Proton on Windows:** VKD3D-Proton requires `dxgi.dll` from DXVK (or DXVK-gplasync) matching the game's architecture (`x64` or `x32`). Vulkanizator pairs them automatically during installation, update, and uninstallation.

> **Note on Zink on Windows:** Mesa3D's `opengl32.dll` requires environment variables when launching the game:
> ```cmd
> GALLIUM_DRIVER=zink
> MESA_LOADER_DRIVER_OVERRIDE=zink
> ```
> Vulkanizator provides a direct **Launch with Zink** button, an optional generated `launch_vulkanizator_zink.bat` helper script, and a one-click copyable Steam launch option:
> ```cmd
> cmd /c "set GALLIUM_DRIVER=zink&&set MESA_LOADER_DRIVER_OVERRIDE=zink&&%command%"
> ```

## Anti-Cheat Warning

> **CRITICAL:** Never install custom graphics DLLs into online multiplayer games protected by kernel-level or tamper-detecting anti-cheat software (Easy Anti-Cheat, BattlEye, Vanguard, Ricochet, GameGuard, XignCode, etc.). Doing so can trigger account bans or prevent the game from launching.

Vulkanizator combines:
1. A **curated JSON compatibility database** (`data/compatibility_db.json`, syncable from GitHub).
2. A **local heuristic anti-cheat scanner** (`data/anticheat_signatures.json`) that inspects game directories for known anti-cheat files and folders.
3. A **safety gate** in the installer that refuses to install into flagged games unless explicitly overridden by the user (e.g., for strictly offline single-player testing).

Note that DXVK, DXVK-gplasync, VKD3D-Proton, and Mesa3D Zink are primarily developed outside native Windows gaming. Compatibility and performance depend on your GPU driver version.

## Features

- **Non-Blocking Multi-Launcher Auto-Detection:** Background `QThread` scanner with live progress bar discovering **Steam**, **Epic Games Launcher**, **GOG Galaxy**, **Ubisoft Connect**, **EA App**, and custom scan folders (each launcher toggleable in Settings), with Unreal Engine `*-Win64-Shipping.exe` prioritization and remembered executable overrides.
- **PE Executable Inspector:** Safely parses PE32/PE32+ standard and **delay-load** import tables to detect architecture (`x86`/`x64`) and graphics APIs (`d3d8`, `d3d9`, `d3d10`, `d3d11`, `d3d12`, `dxgi`, `opengl32`, `vulkan-1`) without loading entire binaries into memory.
- **Multi-Vendor Vulkan Pre-Flight Diagnostics & DXVK-Sarek:** Dynamically probes `vulkan-1.dll` across **NVIDIA**, **AMD Radeon**, **Intel Arc**, and **Intel iGPUs**, warns before installing incompatible versions, and automatically recommends **DXVK-Sarek** for Vulkan 1.1/1.2 GPUs.
- **Visual `dxvk.conf` Editor, Per-Game Env Vars & HUD Test:** Edit `dxvk.conf` without reinstalling (HUD, FPS caps, VSync, latency, async/GPL, preserved custom lines), configure per-game env vars (`DXVK_FILTER_DEVICE_NAME`, `DXVK_HUD`, `VKD3D_CONFIG`, `DXVK_ASYNC`), copy Steam launch options for any layer, and launch directly with **Test with HUD**.
- **Repair Layer, Update All & Shader Cache:** Verifies tracked DLL integrity via SHA-256 with one-click **Repair Layer**, supports driver-aware **Update All Layers**, and clears `*.dxvk-cache` / `vkd3d-proton.cache` shader caches.
- **Safe Install / Update / Uninstall / Clean Directory:** Backs up pre-existing DLLs to `<name>.vulkanizator.bak`, tracks installed files with SHA-256 hashes in `%APPDATA%\Vulkanizator\installs.json`, detects untracked/external DLLs, refuses system directories, and restores backups cleanly.
- **Built-In Log Viewer:** Inspects `*_dxgi.log`, `*_d3d*.log`, `dxvk*.log`, `vkd3d*.log`, and `zink_log.txt` directly in the Game Details panel with actionable error hints.
- **Release & Cache Manager:** Fetches GitHub and GitLab release APIs, downloads archives with progress reporting, safely extracts `.tar.gz`, `.tar.zst`, `.zip`, and `.7z` archives (zip-slip guarded; `tar.exe` + `7z.exe` fallback).
- **Database Sync & App Update Checker:** Syncs `compatibility_db.json` and checks [vpardos/Vulkanizator Releases](https://github.com/vpardos/Vulkanizator/releases) for new app versions.

## Building from Source (Windows)

### Prerequisites
- CMake 3.24+
- Ninja (recommended)
- C++20 compiler (MinGW-w64 UCRT64 GCC 12+ or MSVC 2022)
- Qt 6 (Core, Widgets, Network, and Test for unit tests)
- Optional: 7-Zip (fallback if Windows `tar.exe` lacks `.7z` support on older Windows 10 builds)

### Build with CMake Presets

```powershell
# Using MSYS2 UCRT64
cmake --preset mingw-ucrt64-release
cmake --build --preset mingw-ucrt64-release
ctest --preset mingw-ucrt64-release
```

Or to build a standalone single `.exe` with MSYS2 static Qt 6 (requires `mingw-w64-ucrt-x86_64-qt6-static` and its static system dependencies; see [`.github/workflows/release.yml`](.github/workflows/release.yml) for the full `pacman` package list):

```powershell
cmake --preset mingw-ucrt64-static-release
cmake --build --preset mingw-ucrt64-static-release
ctest --preset mingw-ucrt64-static-release
```

Or with MSVC (from a Developer PowerShell for VS 2022):

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release
ctest --preset msvc-release
```

## Contributing & Documentation

Contributions from both humans and AI coding agents are welcome! Please read:
- [CONTRIBUTING.md](CONTRIBUTING.md) — Pull request workflow, code style, testing, and compatibility database guidelines.
- [AGENTS.md](AGENTS.md) — Rules and invariants specifically for AI agents collaborating on this repository.
- [ARCHITECTURE.md](ARCHITECTURE.md) — Module layout, data flows, and DLL rules.
- [SECURITY.md](SECURITY.md) — Reporting vulnerabilities and safety guarantees.
- [CHANGELOG.md](CHANGELOG.md) — Version history and release notes.

## License

Vulkanizator is licensed under the **GNU General Public License v3.0 (GPL-3.0)**. See [LICENSE](LICENSE) for the full text.
