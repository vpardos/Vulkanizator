#pragma once

/**
 * @file LayerInstaller.h
 * @brief Safe installation, update, uninstallation, backup/restore, and Zink launcher helpers.
 */

#include "core/SettingsStore.h"
#include "core/Types.h"

#include <QString>

namespace vkiz {

/**
 * @brief Installs, updates, and uninstalls DXVK, DXVK-gplasync, VKD3D-Proton, and Mesa3D Zink.
 *
 * Key invariants enforced by this class:
 * - Refuses Windows system directories (Windows, System32, SysWOW64, drive roots).
 * - Refuses anti-cheat flagged games unless InstallOptions::allowAntiCheatOverride is true.
 * - Resolves architecture folders properly (x32/x64 for DXVK, x86/x64 for VKD3D-Proton & Mesa3D).
 * - Pairs VKD3D-Proton with DXVK's dxgi.dll matching the target executable architecture.
 * - Backs up pre-existing user DLLs to <file>.vulkanizator.bak and restores them on uninstall.
 */
class LayerInstaller {
public:
    /** @brief Backup suffix appended to pre-existing DLLs replaced by Vulkanizator. */
    static constexpr const char* kBackupSuffix = ".vulkanizator.bak";

    /** @brief Filename for the generated Zink batch launcher script. */
    static constexpr const char* kZinkLauncherScriptName = "launch_vulkanizator_zink.bat";

    explicit LayerInstaller(const SettingsStore& settingsStore);

    /**
     * @brief Install a translation layer next to the game's selected executable.
     */
    OperationResult install(GameEntry& game, const InstallOptions& options) const;

    /**
     * @brief Update an already-installed layer cleanly while preserving original backups.
     */
    OperationResult update(GameEntry& game, const InstallOptions& options) const;

    /**
     * @brief Uninstall the tracked layer, remove generated helpers, and restore backups.
     */
    OperationResult uninstall(GameEntry& game) const;

    /**
     * @brief Find known DXVK/VKD3D/Zink DLLs (and optionally configs, caches, logs, backups)
     *        present inside dirPath.
     * @param dirPath Directory to inspect (non-recursive).
     * @param includeArtifacts When true, also returns dxvk.conf, Zink .bat, shader caches,
     *                         layer logs, and .vulkanizator.bak backup files.
     * @return Sorted list of absolute file paths.
     */
    static QStringList findLayerFilesInDirectory(const QString& dirPath,
                                                 bool includeArtifacts = false);

    /**
     * @brief Safely remove all DXVK/VKD3D/Zink files, configs, caches, and logs from the game's
     *        target directory while restoring any .vulkanizator.bak backups.
     */
    OperationResult cleanGameDirectory(GameEntry& game) const;

    /**
     * @brief Locate the architecture-specific DLL folder inside an extracted layer cache.
     *
     * Handles both top-level (Mesa3D: x64/, x86/) and single-nested archive roots
     * (DXVK: dxvk-2.x/x32/, x64/; VKD3D-Proton: vkd3d-proton-2.x/x86/, x64/).
     */
    static QString resolveArchBinDir(const QString& layerCacheDir, Architecture arch);

    /**
     * @brief Return true if dirPath is a Windows system directory or drive root.
     */
    static bool isProtectedSystemDirectory(const QString& dirPath);

    /**
     * @brief Build the Steam launch options string required for Zink on Windows.
     */
    static QString buildSteamZinkLaunchOptions();

    /**
     * @brief Launch a game executable directly with Zink environment variables set.
     */
    static OperationResult launchWithZink(const GameEntry& game);

    /**
     * @brief Compute the lowercase hex SHA-256 digest of a file.
     */
    static QString computeFileSha256(const QString& filePath);

private:
    OperationResult removeTrackedFiles(const InstalledLayerState& state,
                                       bool restoreBackups,
                                       bool removeGeneratedConfig) const;
    static QString buildDxvkConfContent(const InstallOptions& options);
    static QString buildZinkBatchContent(const QString& exeFileName);

    const SettingsStore& m_settingsStore;
};

} // namespace vkiz
