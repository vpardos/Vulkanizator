# Vulkanizator Architecture

Vulkanizator separates UI-independent core logic (`vulkanizator_core`) from the Qt 6 Widgets frontend (`vulkanizator`), making all parsing, detection, release management, and filesystem installation logic independently unit-testable.

## High-Level Diagram

```mermaid
flowchart TD
    UI["Qt 6 Widgets UI (src/ui/)"] --> GD["GameDetector"]
    UI --> RM["ReleaseManager"]
    UI --> LI["LayerInstaller"]
    UI --> DB["CompatibilityDatabase"]
    UI --> SS["SettingsStore"]

    GD --> VDF["SteamVdfParser"]
    GD --> PE["PeInspector"]
    GD --> AC["AntiCheatDetector"]
    GD --> DB
    GD --> SS

    RM --> AE["ArchiveExtractor"]
    RM --> SS

    LI --> SS
    LI --> FS["Target Game Directory & Backups"]
    DB --> NET["GitHub / Raw JSON Sync"]
    RM --> API["GitHub & GitLab Release APIs"]
```

## Module Breakdown

### `src/core/` (`vulkanizator_core` static library)

| Module | Responsibility |
| --- | --- |
| `Types.h/.cpp` | Core enums (`Architecture`, `GraphicsApi`, `LayerType`, `CompatibilityStatus`, `GameSource`), data structs, and JSON serialization helpers. |
| `SteamVdfParser.h/.cpp` | Recursive-descent parser for Valve KeyValues (`.vdf` / `.acf`) files with escaped strings and comments. |
| `PeInspector.h/.cpp` | Bounds-checked PE32/PE32+ header & Import Directory reader detecting CPU architecture and imported graphics DLLs without loading entire executables into RAM. |
| `AntiCheatDetector.h/.cpp` | Heuristic directory scanner backed by `data/anticheat_signatures.json` (bounded recursion depth, skips symlinks/reparse points). |
| `CompatibilityDatabase.h/.cpp` | Loads bundled or synced `compatibility_db.json`, matches games by Steam AppID / Epic AppName / executable / normalized title, and supports atomic HTTPS sync. |
| `GameDetector.h/.cpp` | Auto-detects Steam, Epic Games Launcher, and custom scan folders in two phases (fast discovery + per-game inspection) with progress callbacks and cancellation; ranks candidate `.exe` files; enriches entries with PE, anti-cheat, DB, and install state. |
| `ArchiveExtractor.h/.cpp` | Invokes Windows `tar.exe` (or `7z.exe` fallback for `.7z`) via safe argument lists and validates archive paths to prevent zip-slip path traversal. |
| `SettingsStore.h/.cpp` | Persists `%APPDATA%\Vulkanizator\settings.json` and `%APPDATA%\Vulkanizator\installs.json` (exact installed DLLs, SHA-256 hashes, backups, paired DXVK versions). |
| `ReleaseManager.h/.cpp` | Fetches release metadata from GitHub/GitLab APIs, downloads archives with progress signals, extracts to versioned cache folders, and manages local cache. |
| `LayerInstaller.h/.cpp` | Enforces safety guardrails (system dirs, anti-cheat gate, architecture checks), manages backups (`.vulkanizator.bak`), installs/updates/uninstalls layers, writes `dxvk.conf` and Zink `.bat` helpers, and launches games with Zink env vars. |
| `VulkanDiagnostics.h/.cpp` | Dynamically probes `vulkan-1.dll` via `QLibrary` to report GPU, vendor class (`NVIDIA`/`AMD Radeon`/`Intel Arc`/`Intel iGPU`), Vulkan API, vendor-decoded driver version, and key extensions; evaluates compatibility pre-flight warnings for DXVK, VKD3D-Proton (+ paired DXVK), and Zink (including Mesa 25+/26+). |
| `LayerLogInspector.h/.cpp` | Discovers, tail-parses, and safely clears DXVK/VKD3D/Zink log files next to a game executable, extracting errors and actionable diagnostic hints. |
| `AppUpdateChecker.h/.cpp` | Queries `https://api.github.com/repos/vpardos/Vulkanizator/releases/latest` asynchronously and compares semantic version tags against `VULKANIZATOR_VERSION`. |

### `src/ui/` (`vulkanizator` executable)

| Module | Responsibility |
| --- | --- |
| `MainWindow.h/.cpp` | Main shell, toolbar (including Vulkan Diagnostics & Check for Updates), dismissible update and GPU driver banners, non-blocking `QThread` game scanner with determinate progress bar, searchable/filterable game list table, and splitter layout. |
| `GameDetailsPanel.h/.cpp` | Selected game info, executable picker, anti-cheat banner, DB notes, install/update/uninstall/**Clean Directory** actions, untracked DLL display, Zink launch controls, and DXVK/VKD3D/Zink log viewer with error hints. |
| `InstallLayerDialog.h/.cpp` | Layer & version selection, dynamic Vulkan driver pre-flight warning banner, paired DXVK picker for VKD3D-Proton, `dxvk.conf` presets, Zink launcher toggle, and explicit anti-cheat override gate. |
| `ReleaseManagerDialog.h/.cpp` | Tabbed online release browser and local cache manager for all four translation layers. |
| `SettingsDialog.h/.cpp` | Custom scan directories, cache directory, DB sync URL, and theme preference. |

## Translation Layer File Mapping

| Layer | 32-bit Dir | 64-bit Dir | Installed DLLs | Companion Files |
| --- | --- | --- | --- | --- |
| `DXVK` | `x32` | `x64` | `d3d8.dll` (optional), `d3d9.dll`, `d3d10core.dll`, `d3d11.dll`, `dxgi.dll` | Optional `dxvk.conf` |
| `DXVK-gplasync` | `x32` | `x64` | Same as DXVK | Optional `dxvk.conf` (`dxvk.enableAsync = true`) |
| `VKD3D-Proton` | `x86` | `x64` | `d3d12.dll`, `d3d12core.dll` + **`dxgi.dll` from paired DXVK** | Optional `dxvk.conf` |
| `Zink (Mesa3D)` | `x86` | `x64` | `opengl32.dll`, `libgallium_wgl.dll`, optional `libglapi.dll` | Optional `launch_vulkanizator_zink.bat` |

## Backup & Uninstall Invariant

1. When installing a DLL `foo.dll` into a game directory:
   - If `foo.dll` already exists **and** is not already tracked by Vulkanizator, it is renamed to `foo.dll.vulkanizator.bak` and recorded in `InstalledLayerState::backupFiles`.
   - New DLL is copied into place and its SHA-256 hash is recorded in `InstalledLayerState::installedFiles`.
2. When **updating**:
   - Previously tracked DLLs are removed **without** overwriting existing `.vulkanizator.bak` files.
   - New DLLs are copied and hashes updated.
   - Existing user-customized `dxvk.conf` can be preserved.
3. When **uninstalling**:
   - All tracked installed DLLs and Vulkanizator-generated helper scripts/configs are deleted.
   - Every recorded `.vulkanizator.bak` file is restored back to its original path.
   - The game's entry is removed from `installs.json`.

## Data Directory Resolution

1. **Compatibility DB:** `%APPDATA%\Vulkanizator\compatibility_db.json` (if synced and valid) → `<appDir>/data/compatibility_db.json` → embedded Qt resource `:/data/compatibility_db.json`.
2. **Anti-Cheat Signatures:** `<appDir>/data/anticheat_signatures.json` → embedded Qt resource `:/data/anticheat_signatures.json`.
