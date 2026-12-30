# AGENTS.md — Collaboration Rules for AI Coding Agents

This file defines mandatory rules and repository invariants for AI agents working on **Vulkanizator**. Human contributors should also review [CONTRIBUTING.md](CONTRIBUTING.md).

## 1. Architecture & Dependency Boundaries

- **Core vs. UI separation:** `src/core/` (`vulkanizator_core`) MUST NOT depend on `Qt6::Widgets`, `Qt6::Gui`, or `src/ui/`. It may only link `Qt6::Core` and `Qt6::Network`.
- **Standard C++20 & Qt 6 APIs only:** Do not introduce Qt 5 deprecated APIs (`QRegExp`, `QTextCodec`, `QNetworkReply::error` signal, etc.). Use `QRegularExpression`, `QNetworkReply::errorOccurred`, and typed signal-slot pointers.
- **No unnecessary `<windows.h>`:** Prefer `QSettings`, `QFile`, `QDir`, `QProcess`, and fixed-width `<cstdint>` structs so core modules remain warning-clean and free of Win32 macro collisions (`min`, `max`, `ERROR`).
- **Keep dependencies minimal:** Do not add heavy third-party libraries (Boost, Electron, Python runtimes, bundled DLLs) without an explicit maintainer decision.

## 2. Translation Layer Technical Invariants (Do Not Break)

1. **VKD3D-Proton requires DXVK's `dxgi.dll`:**
   On Windows, installing VKD3D-Proton (`d3d12.dll`, `d3d12core.dll`) MUST pair with `dxgi.dll` from DXVK or DXVK-gplasync matching the target game's CPU architecture. Uninstalling VKD3D-Proton must remove all three tracked files and restore any backed-up originals.
2. **Archive architecture folder names differ:**
   - DXVK, DXVK-gplasync & DXVK-Sarek: `x32/` and `x64/`
   - VKD3D-Proton & Mesa3D (`mesa-dist-win`): `x86/` and `x64/`
   Always resolve 32-bit directories via the helper supporting both `x32` and `x86`.
3. **Zink requires environment variables:**
   Mesa3D Zink requires `GALLIUM_DRIVER=zink` and `MESA_LOADER_DRIVER_OVERRIDE=zink`. Never install Zink without keeping the launch helpers (`launchWithZink`, optional `launch_vulkanizator_zink.bat`, Steam launch option string) accurate.
4. **Never commit upstream binaries:**
   Do NOT commit `.dll`, `.7z`, `.tar.gz`, `.tar.zst`, or `.zip` translation layer binaries into this repository. Releases are fetched dynamically at runtime from upstream GitHub/GitLab APIs.

## 3. Safety & Security Rules (Non-Negotiable)

- **Anti-Cheat protection:** Never bypass, weaken, or silently suppress anti-cheat warnings or the `allowAntiCheatOverride` safety gate in `LayerInstaller`. Never add instructions or features intended to defeat online anti-cheat.
- **Backup & uninstall fidelity:** Every file written by `LayerInstaller` must be tracked in `InstalledLayerState`. Pre-existing user DLLs must be backed up to `.vulkanizator.bak` and restored on uninstall. Updates must never clobber an existing `.vulkanizator.bak` backup.
- **System directory guard:** Never allow `LayerInstaller` to write to or delete files in Windows system directories (`Windows`, `System32`, `SysWOW64`, drive roots).
- **Safe process execution:** Always invoke `tar.exe`, `7z.exe`, and game executables with `QProcess` argument lists (`QStringList`), never through shell command string concatenation.
- **Archive extraction safety:** Always guard archive extraction against path traversal (zip-slip) and absolute paths.
- **PE parser safety:** `PeInspector` must validate every file offset, header signature, section RVA, and byte count against the file size before reading. Never crash or allocate unbounded memory on malformed executables.

## 4. Documentation, Data & Verification

- Document all public classes, structs, enums, and methods with Doxygen comments (`/** ... */`).
- Any change to `data/compatibility_db.json` MUST remain valid against `data/compatibility_db.schema.json`.
- Add or update unit tests in `tests/` for every behavioral change in `src/core/`.
- Keep PRs scoped, clean, and strictly free of untracked build artifacts.
- Clearly report in PR descriptions which commands/tests you actually ran and which could not be run in your environment.
