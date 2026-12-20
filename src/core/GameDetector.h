#pragma once

/**
 * @file GameDetector.h
 * @brief Auto-detects installed games from Steam, Epic Games Launcher, and custom folders.
 */

#include "core/AntiCheatDetector.h"
#include "core/CompatibilityDatabase.h"
#include "core/SettingsStore.h"
#include "core/Types.h"

#include <QString>
#include <QStringList>
#include <QVector>
#include <atomic>
#include <functional>

namespace vkiz {

/**
 * @brief Callback invoked during game discovery/inspection to report progress.
 * @param message Human-readable status text describing the current step.
 * @param completed Number of games inspected so far (0 during discovery phase).
 * @param total Total discovered games to inspect (0 during indeterminate discovery phase).
 */
using ScanProgressCallback = std::function<void(const QString& message, int completed, int total)>;

/**
 * @brief Discovers games and enriches them with PE info, anti-cheat findings, DB entries, and
 *        current Vulkanizator installation state.
 */
class GameDetector {
public:
    /**
     * @brief Construct a GameDetector using the provided database, AC detector, and settings store.
     */
    GameDetector(const CompatibilityDatabase& db, const AntiCheatDetector& acDetector,
                 const SettingsStore& settingsStore);

    /**
     * @brief Override the Epic manifests directory (useful for unit tests).
     */
    void setEpicManifestsDirOverride(const QString& dir) { m_epicManifestsOverride = dir; }

    /**
     * @brief Override Steam library roots (useful for unit tests).
     */
    void setSteamRootOverride(const QString& dir) { m_steamRootOverride = dir; }

    /**
     * @brief Scan all enabled sources (Steam, Epic, custom folders, manual executables).
     *
     * Runs in two phases: fast manifest/folder discovery (progress total == 0) followed by
     * per-game executable inspection, anti-cheat scanning, and DB enrichment (determinate progress).
     *
     * @param progressCallback Optional callback invoked as scanning progresses.
     * @param cancelFlag Optional atomic boolean checked between games to abort early.
     */
    QVector<GameEntry> detectAll(const ScanProgressCallback& progressCallback = nullptr,
                                 const std::atomic_bool* cancelFlag = nullptr) const;

    /** @brief Detect Steam games via registry + libraryfolders.vdf + appmanifest_*.acf. */
    QVector<GameEntry> detectSteamGames() const;

    /** @brief Detect Epic Games Launcher titles via ProgramData JSON .item manifests. */
    QVector<GameEntry> detectEpicGames() const;

    /** @brief Scan custom folders recursively for candidate game executables. */
    QVector<GameEntry> detectCustomFolderGames(const QStringList& folders) const;

    /** @brief Build a GameEntry from a single manually selected executable path. */
    GameEntry createManualGame(const QString& executablePath) const;

    /** @brief Re-enrich a single game (e.g., after DB sync or layer install/uninstall). */
    void enrichGame(GameEntry& game) const;

    /** @brief Locate the Steam installation directory on Windows via registry or default paths. */
    static QString findSteamInstallDir();

    /** @brief Return the default Epic Games Launcher manifests directory. */
    static QString defaultEpicManifestsDir();

    /** @brief Return true if an executable filename matches common redist/helper/crash tools. */
    static bool isIgnoredExecutableName(const QString& fileName);

private:
    QVector<ExecutableInfo> findCandidateExecutables(const QString& rootDir,
                                                     const QString& preferredExe = {}) const;
    void pickDefaultExecutable(GameEntry& game, const QString& preferredExe = {}) const;

    const CompatibilityDatabase& m_db;
    const AntiCheatDetector& m_acDetector;
    const SettingsStore& m_settingsStore;
    QString m_epicManifestsOverride;
    QString m_steamRootOverride;
};

} // namespace vkiz
