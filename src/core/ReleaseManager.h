#pragma once

/**
 * @file ReleaseManager.h
 * @brief Fetches upstream release metadata, downloads archives, and manages local cache.
 *
 * Supported upstream repositories:
 * - DXVK:          https://api.github.com/repos/doitsujin/dxvk/releases
 * - DXVK-gplasync: https://gitlab.com/api/v4/projects/Ph42oN%2Fdxvk-gplasync/releases
 * - DXVK-Sarek:    https://api.github.com/repos/pythonlover02/DXVK-Sarek/releases
 * - VKD3D-Proton:  https://api.github.com/repos/HansKristian-Work/vkd3d-proton/releases
 * - Zink (Mesa3D): https://api.github.com/repos/pal1000/mesa-dist-win/releases
 */

#include "core/Types.h"
#include "core/VulkanDiagnostics.h"

#include <QMap>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace vkiz {

/** @brief Manages online release fetching, downloading, extraction, and cache inspection. */
class ReleaseManager : public QObject {
    Q_OBJECT

public:
    /**
     * @brief Construct a ReleaseManager caching files under cacheDir.
     */
    explicit ReleaseManager(const QString& cacheDir, QObject* parent = nullptr);

    /** @brief Update the root cache directory path. */
    void setCacheDir(const QString& cacheDir);

    /** @brief Return the root cache directory path. */
    QString cacheDir() const { return m_cacheDir; }

    /** @brief Return the extracted directory path for a specific layer version. */
    QString versionCacheDir(LayerType layer, const QString& version) const;

    /** @brief Return list of locally cached version strings for layer (newest first). */
    QStringList cachedVersions(LayerType layer) const;

    /** @brief Delete a locally cached version folder for layer. */
    OperationResult removeCachedVersion(LayerType layer, const QString& version) const;

    /**
     * @brief Asynchronously fetch available upstream releases for layer.
     */
    void fetchReleases(LayerType layer);

    /**
     * @brief Asynchronously download and extract the primary archive asset of release.
     */
    void downloadAndExtract(const ReleaseInfo& release);

    /** @brief Return the most recently fetched online releases for layer (empty if unfetched). */
    QVector<ReleaseInfo> fetchedReleases(LayerType layer) const;

    /**
     * @brief Parse upstream release JSON (GitHub or GitLab depending on layer).
     */
    static QVector<ReleaseInfo> parseReleasesJson(LayerType layer, const QByteArray& json);

    /**
     * @brief Select the newest release newer than currentVersion that is compatible with vulkanReport.
     *
     * Skips prereleases unless currentVersion itself contains a prerelease suffix.
     * @return Pointer into releases, or nullptr if no compatible update is available.
     */
    static const ReleaseInfo* findBestCompatibleUpdate(const QVector<ReleaseInfo>& releases,
                                                       const QString& currentVersion,
                                                       LayerType layer,
                                                       const VulkanReport& vulkanReport,
                                                       const QString& pairedDxvkVersion = {});

    /** @brief Return the upstream API URL used for layer. */
    static QUrl releaseApiUrl(LayerType layer);

    /** @brief Sanitize a version/tag string for safe use as a filesystem folder name. */
    static QString sanitizeVersionName(const QString& version);

signals:
    /** @brief Emitted when fetchReleases completes. */
    void releasesFetched(vkiz::LayerType layer, const QVector<vkiz::ReleaseInfo>& releases,
                         const QString& errorMessage);

    /** @brief Emitted periodically while downloading an archive. */
    void downloadProgress(vkiz::LayerType layer, const QString& version, qint64 bytesReceived,
                          qint64 bytesTotal);

    /** @brief Emitted when a release finishes downloading and extracting (or fails). */
    void downloadFinished(vkiz::LayerType layer, const QString& version, bool success,
                          const QString& message);

private:
    static QVector<ReleaseInfo> parseGitHubReleases(LayerType layer, const QByteArray& json);
    static QVector<ReleaseInfo> parseGitLabReleases(LayerType layer, const QByteArray& json);

    QString m_cacheDir;
    QNetworkAccessManager m_network;
    QMap<LayerType, QVector<ReleaseInfo>> m_remoteReleases;
};

} // namespace vkiz
