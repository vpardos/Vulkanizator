# Changelog

All notable changes to **Vulkanizator** will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.2.0] - 2026-12-29

### Added
- **DXVK-Sarek support (`pythonlover02/DXVK-Sarek`):** Full release fetching, installation, pre-flight compatibility (Vulkan 1.1+), and automatic recommendation for legacy Vulkan 1.1/1.2 GPUs.
- **Additional game launchers:** Auto-detection for **GOG Galaxy**, **Ubisoft Connect**, and **EA App** (via Windows registry / `QSettings`), with per-launcher toggles in Settings and source filters in the main window.
- **Visual `dxvk.conf` editor (`DxvkConfig` + `DxvkConfigDialog`):** Comment-preserving parser and graphical editor for `dxvk.hud`, FPS limits, VSync (`dxgi.syncInterval`), `tearFree`, frame latency, compiler threads, and async/GPL options without reinstalling layers.
- **Per-game environment variables & "Test with HUD":** Configure `DXVK_FILTER_DEVICE_NAME` (populated from detected GPUs), `DXVK_HUD`, `VKD3D_CONFIG`, `DXVK_ASYNC`, and custom variables per game, copy generalized Steam launch options for any layer, and launch directly with a temporary HUD/diagnostic overlay.
- **SHA-256 layer integrity check & "Repair Layer":** Detects missing or externally overwritten layer DLLs (e.g., after Steam/Epic file verification) and restores them from local cache while preserving `.vulkanizator.bak` backups and `dxvk.conf`.
- **Shader cache inspection & cleanup:** Displays shader cache file count and size (`*.dxvk-cache`, `vkd3d-proton.cache*`, `mesa_shader_cache*`) with a one-click **Clear Shader Cache** button.
- **Layer update indicators & "Update All Layers":** Shows driver-compatible update badges in the game table and updates eligible installed layers in batch while respecting `VulkanDiagnostics` and anti-cheat safety gates.

### Improved
- **Executable & graphics API detection:** `PeInspector` now inspects PE32/PE32+ **delay-load import directories** (index 13) in addition to standard imports; `GameDetector` prioritizes Unreal Engine `*-Win64-Shipping.exe` / `Binaries/Win64` binaries over small root bootstrappers and remembers per-game user executable selections across rescans.
- **Smart "Download Latest":** Automatically selects the newest upstream release compatible with the host GPU driver in `InstallLayerDialog`.
- **Expanded unit test suite:** Added `test_dxvk_config` and `test_game_detector`, plus new tests for PE delay-load imports, DXVK-Sarek, integrity repair, shader caches, generalized Steam launch options, and driver-aware update selection (10 test suites total).

## [0.1.1] - 2026-12-21

### Changed
- Release builds now ship as a **single standalone portable Windows x64 `.exe`** (`Vulkanizator-v0.1.1-win64.exe`) statically linked against Qt 6 (MSYS2 UCRT64 `qt6-static`) and MinGW runtimes — no installation or external DLLs required.
- Removed unused `Qt6::Svg` dependency to slim builds and fix Qt 6.8.3 CI installation.

### Added
- Windows PE version metadata (`VS_VERSION_INFO`) embedded in `vulkanizator.exe`.
- GitHub build provenance attestations (`actions/attest-build-provenance`) and automated non-system DLL import verification in the release workflow.
- `mingw-ucrt64-static-release` CMake preset and unit tests covering standalone `.exe` release assets and Windows HTTPS/TLS (`QSslSocket::supportsSsl()`).

## [0.1.0] - 2026-12-20

### Added
- **Translation layer management** for **DXVK** (`doitsujin/dxvk`), **DXVK-gplasync** (`Ph42oN/dxvk-gplasync`), **VKD3D-Proton** (`HansKristian-Work/vkd3d-proton`, automatically paired with DXVK's `dxgi.dll`), and **Zink via Mesa3D** (`pal1000/mesa-dist-win`).
- **Auto-detection** for **Steam** (`libraryfolders.vdf` & `appmanifest_*.acf`), **Epic Games Launcher** (`.item` manifests), and custom scan folders.
- **Non-blocking background game scanning** on a dedicated `QThread` with live determinate progress reporting and clean cancellation on exit.
- **Bounds-checked PE32/PE32+ inspector** detecting executable architecture (`x86`/`x64`) and imported graphics APIs (`d3d8`, `d3d9`, `d3d10`, `d3d11`, `d3d12`, `dxgi`, `opengl32`, `vulkan-1`).
- **Anti-cheat protection** combining a curated compatibility database (`data/compatibility_db.json`, 32 initial titles) with a local heuristic scanner (`data/anticheat_signatures.json`, 9 anti-cheat families) and an explicit safety override gate.
- **Safe backup, update, uninstall & Clean Game Directory:** Backs up pre-existing DLLs to `.vulkanizator.bak`, tracks SHA-256 hashes in `%APPDATA%\Vulkanizator\installs.json`, detects untracked/external layer DLLs, shares directory-level install tracking across multiple executables, and safely cleans all layer artifacts while restoring backups.
- **Multi-vendor Vulkan pre-flight diagnostics:** Dynamically probes `vulkan-1.dll` and checks compatibility across **NVIDIA**, **AMD Radeon**, **Intel Arc**, and **Intel iGPUs** (including DXVK 3.x, VKD3D-Proton 3.x, legacy Vulkan `< 1.3`, and Mesa3D 25+/26+ Zink warnings).
- **Translation layer log viewer:** Discovers, tail-parses, and cleans `*_dxgi.log`, `*_d3d*.log`, `dxvk*.log`, `vkd3d*.log`, and `zink_log.txt` directly in the Game Details panel with actionable error hints.
- **Zink launch helpers:** Direct **Launch with Zink** button, optional `launch_vulkanizator_zink.bat` helper script, and space-free copyable Steam launch option string (`cmd /c "set GALLIUM_DRIVER=zink&&set MESA_LOADER_DRIVER_OVERRIDE=zink&&%command%"`).
- **Release & Cache Manager:** Fetches GitHub/GitLab releases, downloads archives with progress reporting, safely extracts `.tar.gz`, `.tar.zst`, `.zip`, and `.7z` archives with zip-slip protection (`tar.exe` + `7z.exe` fallback).
- **GitHub database sync & app update checker:** Syncs `data/compatibility_db.json` from `vpardos/Vulkanizator` and checks GitHub Releases for newer Vulkanizator versions (silently on startup and manually via toolbar).
- **Embedded application icon**, dark theme QSS stylesheet, GPL-3.0 licensing, contributor/AI-agent guidelines, JSON schema CI validation, and automated GitHub Releases packaging workflow.
