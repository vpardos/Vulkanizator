#pragma once

/**
 * @file AppUpdateChecker.h
 * @brief Checks GitHub Releases for newer versions of Vulkanizator.
 */

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QUrl>

namespace vkiz {

/** @brief Result metadata returned by a GitHub latest-release check. */
struct AppUpdateInfo {
    QString currentVersion;
    QString latestVersion;
    bool updateAvailable = false;
    bool noReleasesPublished = false;
    QString releaseName;
    QString releaseNotes;
    QUrl htmlUrl;
    QUrl assetDownloadUrl;
    QDateTime publishedAt;
};

/** @brief Asynchronously queries GitHub Releases API for Vulkanizator updates. */
class AppUpdateChecker : public QObject {
    Q_OBJECT

public:
    explicit AppUpdateChecker(QObject* parent = nullptr);

    /**
     * @brief Check apiUrl asynchronously for a newer Vulkanizator release.
     * @param apiUrl GitHub Releases API endpoint returning a single release JSON object.
     */
    void checkForUpdates(
        const QUrl& apiUrl = QUrl(QStringLiteral(VULKANIZATOR_RELEASES_API_URL)));

    /**
     * @brief Compare two semantic version tags (ignoring optional leading 'v'/'V').
     * @return -1 if a < b, 0 if equal, 1 if a > b.
     */
    static int compareVersions(const QString& a, const QString& b);

    /**
     * @brief Parse a GitHub latest-release JSON payload into AppUpdateInfo.
     * @return True if JSON contained a valid tag_name.
     */
    static bool parseLatestReleaseJson(const QByteArray& json, const QString& currentVersion,
                                       AppUpdateInfo& outInfo, QString* errorMessage = nullptr);

signals:
    /** @brief Emitted when an update check finishes (success, no releases, or error). */
    void updateCheckFinished(const vkiz::AppUpdateInfo& info, const QString& errorMessage);

private:
    QNetworkAccessManager m_network;
};

} // namespace vkiz
