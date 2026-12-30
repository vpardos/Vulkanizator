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

/** @brief Lightweight descriptor returned by launcher discovery before PE inspection. */
struct LauncherGameRecord {
    QString id;
    QString title;
    GameSource source = GameSource::Manual;
    QString installDir;
    QString preferredExe;
};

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

    /** @brief Override the Epic manifests directory (useful for unit tests). */
    void setEpicManifestsDirOverride(const QString& dir) { m_epicManifestsOverride = dir; }

    /** @brief Override Steam library roots (useful for unit tests). */
    void setSteamRootOverride(const QString& dir) { m_steamRootOverride = dir; }

    /** @brief Override GOG Galaxy discovered records (useful for unit tests). */
    void setGogGamesOverride(const QVector<LauncherGameRecord>& records) {
        m_hasGogOverride = true;
        m_gogOverride = records;
    }

    /** @brief Override Ubisoft Connect discovered records (useful for unit tests). */
    void setUbisoftGamesOverride(const QVector<LauncherGameRecord>& records) {
        m_hasUbisoftOverride = true;
        m_ubisoftOverride = records;
    }

    /** @brief Override EA App discovered records (useful for unit tests). */
    void setEaGamesOverride(const QVector<LauncherGameRecord>& records) {
        m_hasEaOverride = true;
        m_eaOverride = records;
    }

    /**
     * @brief Scan all enabled sources (Steam, Epic, GOG, Ubisoft, EA App, custom folders, manual).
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

    /** @brief Detect GOG Galaxy titles via Windows registry keys. */
    QVector<GameEntry> detectGogGames() const;

    /** @brief Detect Ubisoft Connect titles via Windows registry keys. */
    QVector<GameEntry> detectUbisoftGames() const;

    /** @brief Detect EA App / Origin titles via Windows registry keys and default library dir. */
    QVector<GameEntry> detectEaAppGames() const;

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
    QVector<LauncherGameRecord> discoverGogRecords() const;
    QVector<LauncherGameRecord> discoverUbisoftRecords() const;
    QVector<LauncherGameRecord> discoverEaRecords() const;
    QVector<GameEntry> materializeLauncherRecords(const QVector<LauncherGameRecord>& records) const;
    QVector<ExecutableInfo> findCandidateExecutables(const QString& rootDir,
                                                     const QString& preferredExe = {}) const;
    void pickDefaultExecutable(GameEntry& game, const QString& preferredExe = {},
                               const QString& rememberedPath = {}) const;

    const CompatibilityDatabase& m_db;
    const AntiCheatDetector& m_acDetector;
    const SettingsStore& m_settingsStore;
    QString m_epicManifestsOverride;
    QString m_steamRootOverride;
    bool m_hasGogOverride = false;
    QVector<LauncherGameRecord> m_gogOverride;
    bool m_hasUbisoftOverride = false;
    QVector<LauncherGameRecord> m_ubisoftOverride;
    bool m_hasEaOverride = false;
    QVector<LauncherGameRecord> m_eaOverride;
};

} // namespace vkiz
