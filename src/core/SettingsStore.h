#pragma once

/**
 * @file SettingsStore.h
 * @brief Persistent JSON storage for user preferences, manual games, and installed layers.
 */

#include "core/Types.h"

#include <QMap>
#include <QString>
#include <QStringList>

namespace vkiz {

/** @brief User-configurable application settings stored in settings.json. */
struct AppSettings {
    QStringList customScanDirs;
    QStringList manualGameExecutables;
    QString cacheDir;
    QString dbSyncUrl;
    QString theme = QStringLiteral("dark"); ///< "dark" or "system"

    /** @brief Per-launcher auto-detection toggles. */
    bool scanSteam = true;
    bool scanEpic = true;
    bool scanGog = true;
    bool scanUbisoft = true;
    bool scanEaApp = true;

    /** @brief Remembered user-selected executable absolute path keyed by game ID. */
    QMap<QString, QString> selectedExecutables;

    /** @brief Per-game custom environment variables keyed by game ID. */
    QMap<QString, QMap<QString, QString>> gameEnvVars;
};

/**
 * @brief Persists Vulkanizator settings and per-executable installation manifests.
 *
 * By default writes to %APPDATA%/Vulkanizator/ (settings.json and installs.json),
 * but accepts a custom base directory for isolated unit testing.
 */
class SettingsStore {
public:
    /**
     * @brief Construct a SettingsStore rooted at baseDir (defaults to AppDataLocation).
     */
    explicit SettingsStore(const QString& baseDir = {});

    /** @brief Return the root configuration directory path. */
    QString baseDir() const { return m_baseDir; }

    /** @brief Return the default database sync target path. */
    QString syncedDatabasePath() const;

    /** @brief Load application settings from disk (returns defaults if missing). */
    AppSettings loadSettings() const;

    /** @brief Persist application settings atomically to settings.json. */
    bool saveSettings(const AppSettings& settings) const;

    /** @brief Load all installed layer records keyed by normalized executable path. */
    QMap<QString, InstalledLayerState> loadInstalls() const;

    /** @brief Lookup installed layer state for a specific executable path. */
    bool findInstall(const QString& executablePath, InstalledLayerState& out) const;

    /** @brief Lookup any installed layer record whose executable resides in dirPath. */
    bool findInstallInDirectory(const QString& dirPath, InstalledLayerState& out) const;

    /** @brief Insert or update an installed layer record and persist installs.json. */
    bool setInstall(const InstalledLayerState& state) const;

    /** @brief Remove an installed layer record for executablePath and persist installs.json. */
    bool removeInstall(const QString& executablePath) const;

    /** @brief Remove all installed layer records whose executable resides in dirPath. */
    bool removeInstallsInDirectory(const QString& dirPath) const;

    /** @brief Return the remembered executable path for gameId, or empty string. */
    QString selectedExecutableForGame(const QString& gameId) const;

    /** @brief Persist the user's preferred executable path for gameId. */
    bool setSelectedExecutableForGame(const QString& gameId, const QString& executablePath) const;

    /** @brief Return the persisted custom environment variables for gameId. */
    QMap<QString, QString> envVarsForGame(const QString& gameId) const;

    /** @brief Persist custom environment variables for gameId (empty map clears entry). */
    bool setEnvVarsForGame(const QString& gameId, const QMap<QString, QString>& envVars) const;

    /** @brief Normalize a Windows file path for consistent map keys. */
    static QString normalizePathKey(const QString& path);

private:
    bool saveInstalls(const QMap<QString, InstalledLayerState>& installs) const;

    QString m_baseDir;
    QString m_settingsPath;
    QString m_installsPath;
};

} // namespace vkiz
