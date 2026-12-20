#pragma once

/**
 * @file CompatibilityDatabase.h
 * @brief Loads, matches, and optionally syncs the curated game compatibility JSON database.
 */

#include "core/Types.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

namespace vkiz {

/**
 * @brief Manages Vulkanizator's game compatibility and anti-cheat database.
 *
 * Resolution priority on loadDefault():
 * 1. Synced user database (%APPDATA%/Vulkanizator/compatibility_db.json)
 * 2. Disk file next to executable (<appDir>/data/compatibility_db.json)
 * 3. Embedded Qt resource (:/data/compatibility_db.json)
 */
class CompatibilityDatabase : public QObject {
    Q_OBJECT

public:
    explicit CompatibilityDatabase(QObject* parent = nullptr);

    /**
     * @brief Load a compatibility database from a JSON file path or Qt resource.
     */
    bool loadFromFile(const QString& path, QString* errorMessage = nullptr);

    /**
     * @brief Load the database from raw JSON bytes (validates structure before replacing entries).
     */
    bool loadFromJsonBytes(const QByteArray& bytes, QString* errorMessage = nullptr);

    /**
     * @brief Load using default resolution order (synced file -> appDir/data -> resource).
     */
    bool loadDefault();

    /**
     * @brief Match a game against loaded entries by Steam AppID, Epic AppName, executable, or title.
     * @return Matching CompatibilityEntry pointer, or nullptr if not found.
     */
    const CompatibilityEntry* matchGame(const GameEntry& game) const;

    /** @brief Lookup by Steam AppID string. */
    const CompatibilityEntry* findBySteamAppId(const QString& appId) const;

    /** @brief Lookup by executable filename (case-insensitive). */
    const CompatibilityEntry* findByExecutable(const QString& exeFileName) const;

    /** @brief Return all loaded database entries. */
    const QVector<CompatibilityEntry>& entries() const { return m_entries; }

    /** @brief Return the database's updatedAt string (YYYY-MM-DD). */
    QString updatedAt() const { return m_updatedAt; }

    /** @brief Return the path or resource where the current database was loaded from. */
    QString sourcePath() const { return m_sourcePath; }

    /**
     * @brief Asynchronously download and validate an updated database JSON from url.
     * @param url HTTPS URL returning a valid compatibility_db.json document.
     * @param savePath Destination file path to atomically overwrite on success.
     */
    void syncFromUrl(const QUrl& url, const QString& savePath);

signals:
    /** @brief Emitted when an async sync completes successfully. */
    void syncFinished(bool success, const QString& message);

private:
    static QString normalizeTitle(const QString& title);

    QVector<CompatibilityEntry> m_entries;
    QString m_updatedAt;
    QString m_sourcePath;
    QNetworkAccessManager m_network;
};

} // namespace vkiz
