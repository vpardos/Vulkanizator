#include "core/ReleaseManager.h"

#include "core/AppUpdateChecker.h"
#include "core/ArchiveExtractor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>

namespace vkiz {
namespace {

bool matchesPrimaryAsset(LayerType layer, const QString& assetName) {
    const QString lower = assetName.toLower();
    switch (layer) {
    case LayerType::Dxvk:
        return lower.startsWith(QStringLiteral("dxvk-")) &&
               !lower.contains(QStringLiteral("native")) &&
               !lower.contains(QStringLiteral("gplasync")) &&
               !lower.contains(QStringLiteral("sarek")) &&
               lower.endsWith(QStringLiteral(".tar.gz"));
    case LayerType::DxvkGplAsync:
        return lower.contains(QStringLiteral("dxvk-gplasync")) &&
               lower.endsWith(QStringLiteral(".tar.gz"));
    case LayerType::DxvkSarek:
        return lower.startsWith(QStringLiteral("dxvk-sarek")) &&
               lower.endsWith(QStringLiteral(".tar.gz"));
    case LayerType::Vkd3dProton:
        return lower.startsWith(QStringLiteral("vkd3d-proton-")) &&
               lower.endsWith(QStringLiteral(".tar.zst"));
    case LayerType::Zink:
        return lower.startsWith(QStringLiteral("mesa3d-")) &&
               lower.contains(QStringLiteral("release-msvc")) &&
               lower.endsWith(QStringLiteral(".7z"));
    }
    return false;
}

QNetworkRequest makeApiRequest(const QUrl& url) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Vulkanizator/%1").arg(QStringLiteral(VULKANIZATOR_VERSION)));
    req.setRawHeader("Accept", "application/json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(20000);
    return req;
}

} // namespace

ReleaseManager::ReleaseManager(const QString& cacheDir, QObject* parent)
    : QObject(parent), m_cacheDir(cacheDir) {}

void ReleaseManager::setCacheDir(const QString& cacheDir) {
    m_cacheDir = cacheDir;
}

QString ReleaseManager::sanitizeVersionName(const QString& version) {
    static const QRegularExpression kInvalid(QStringLiteral("[^A-Za-z0-9._+-]"));
    QString out = version.trimmed();
    out.replace(kInvalid, QStringLiteral("_"));
    if (out.isEmpty() || out == QStringLiteral(".") || out == QStringLiteral("..")) {
        out = QStringLiteral("unknown");
    }
    return out;
}

QString ReleaseManager::versionCacheDir(LayerType layer, const QString& version) const {
    return QDir::cleanPath(m_cacheDir + QLatin1Char('/') + layerTypeToId(layer) + QLatin1Char('/') +
                           sanitizeVersionName(version));
}

QStringList ReleaseManager::cachedVersions(LayerType layer) const {
    const QDir dir(m_cacheDir + QLatin1Char('/') + layerTypeToId(layer));
    if (!dir.exists()) {
        return {};
    }
    QStringList versions = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
    return versions;
}

OperationResult ReleaseManager::removeCachedVersion(LayerType layer, const QString& version) const {
    const QString path = versionCacheDir(layer, version);
    QDir dir(path);
    if (!dir.exists()) {
        return OperationResult::fail(QStringLiteral("Cached version directory not found."));
    }
    if (!dir.removeRecursively()) {
        return OperationResult::fail(
            QStringLiteral("Failed to delete cached directory '%1'.").arg(path));
    }
    return OperationResult::ok(QStringLiteral("Removed cached %1 %2.")
                                   .arg(layerTypeToString(layer), version));
}

QUrl ReleaseManager::releaseApiUrl(LayerType layer) {
    switch (layer) {
    case LayerType::Dxvk:
        return QUrl(QStringLiteral("https://api.github.com/repos/doitsujin/dxvk/releases?per_page=20"));
    case LayerType::DxvkGplAsync:
        return QUrl(QStringLiteral(
            "https://gitlab.com/api/v4/projects/Ph42oN%2Fdxvk-gplasync/releases?per_page=20"));
    case LayerType::DxvkSarek:
        return QUrl(QStringLiteral(
            "https://api.github.com/repos/pythonlover02/DXVK-Sarek/releases?per_page=20"));
    case LayerType::Vkd3dProton:
        return QUrl(QStringLiteral(
            "https://api.github.com/repos/HansKristian-Work/vkd3d-proton/releases?per_page=20"));
    case LayerType::Zink:
        return QUrl(QStringLiteral(
            "https://api.github.com/repos/pal1000/mesa-dist-win/releases?per_page=20"));
    }
    return {};
}

QVector<ReleaseInfo> ReleaseManager::fetchedReleases(LayerType layer) const {
    return m_remoteReleases.value(layer);
}

QVector<ReleaseInfo> ReleaseManager::parseReleasesJson(LayerType layer, const QByteArray& json) {
    return (layer == LayerType::DxvkGplAsync) ? parseGitLabReleases(layer, json)
                                              : parseGitHubReleases(layer, json);
}

const ReleaseInfo* ReleaseManager::findBestCompatibleUpdate(const QVector<ReleaseInfo>& releases,
                                                            const QString& currentVersion,
                                                            LayerType layer,
                                                            const VulkanReport& vulkanReport,
                                                            const QString& pairedDxvkVersion) {
    const bool allowPrerelease = currentVersion.contains(QLatin1Char('-'));
    const ReleaseInfo* best = nullptr;

    for (const ReleaseInfo& rel : releases) {
        if (rel.version.isEmpty()) continue;
        if (rel.isPrerelease && !allowPrerelease) continue;
        if (!currentVersion.isEmpty() &&
            AppUpdateChecker::compareVersions(currentVersion, rel.version) >= 0) {
            continue;
        }
        if (vulkanReport.loaderFound && vulkanReport.primaryGpu() != nullptr) {
            const PreflightResult pf = VulkanDiagnostics::evaluateLayerCompatibility(
                vulkanReport, layer, rel.version, pairedDxvkVersion);
            if (!pf.compatible) {
                continue;
            }
        }
        if (!best || AppUpdateChecker::compareVersions(best->version, rel.version) < 0) {
            best = &rel;
        }
    }
    return best;
}

void ReleaseManager::fetchReleases(LayerType layer) {
    const QUrl url = releaseApiUrl(layer);
    QNetworkReply* reply = m_network.get(makeApiRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, layer]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit releasesFetched(layer, {},
                                 QStringLiteral("Failed to fetch %1 releases: %2")
                                     .arg(layerTypeToString(layer), reply->errorString()));
            return;
        }

        const QByteArray payload = reply->readAll();
        QVector<ReleaseInfo> releases = parseReleasesJson(layer, payload);

        const QStringList cached = cachedVersions(layer);
        for (ReleaseInfo& r : releases) {
            r.isCached = cached.contains(sanitizeVersionName(r.version));
        }

        m_remoteReleases.insert(layer, releases);
        emit releasesFetched(layer, releases, {});
    });
}

QVector<ReleaseInfo> ReleaseManager::parseGitHubReleases(LayerType layer,
                                                         const QByteArray& json) {
    QVector<ReleaseInfo> out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) {
        return out;
    }

    for (const QJsonValue& val : doc.array()) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        if (obj.value(QStringLiteral("draft")).toBool(false)) {
            continue;
        }

        ReleaseInfo info;
        info.layer = layer;
        info.tagName = obj.value(QStringLiteral("tag_name")).toString();
        info.version = info.tagName;
        info.htmlUrl = obj.value(QStringLiteral("html_url")).toString();
        info.isPrerelease = obj.value(QStringLiteral("prerelease")).toBool(false);
        info.publishedAt = QDateTime::fromString(
            obj.value(QStringLiteral("published_at")).toString(), Qt::ISODate);

        for (const QJsonValue& assetVal : obj.value(QStringLiteral("assets")).toArray()) {
            if (!assetVal.isObject()) {
                continue;
            }
            const QJsonObject a = assetVal.toObject();
            const QString name = a.value(QStringLiteral("name")).toString();
            if (matchesPrimaryAsset(layer, name)) {
                info.primaryAsset.name = name;
                info.primaryAsset.downloadUrl =
                    QUrl(a.value(QStringLiteral("browser_download_url")).toString());
                info.primaryAsset.sizeBytes =
                    static_cast<qint64>(a.value(QStringLiteral("size")).toDouble(0));
                break;
            }
        }

        if (info.primaryAsset.downloadUrl.isValid() && !info.version.isEmpty()) {
            out.append(std::move(info));
        }
    }
    return out;
}

QVector<ReleaseInfo> ReleaseManager::parseGitLabReleases(LayerType layer,
                                                         const QByteArray& json) {
    QVector<ReleaseInfo> out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) {
        return out;
    }

    for (const QJsonValue& val : doc.array()) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        ReleaseInfo info;
        info.layer = layer;
        info.tagName = obj.value(QStringLiteral("tag_name")).toString();
        info.version = info.tagName;
        info.htmlUrl = obj.value(QStringLiteral("_links"))
                           .toObject()
                           .value(QStringLiteral("self"))
                           .toString();
        info.publishedAt = QDateTime::fromString(
            obj.value(QStringLiteral("released_at")).toString(), Qt::ISODate);

        const QJsonArray links = obj.value(QStringLiteral("assets"))
                                     .toObject()
                                     .value(QStringLiteral("links"))
                                     .toArray();
        for (const QJsonValue& linkVal : links) {
            if (!linkVal.isObject()) {
                continue;
            }
            const QJsonObject l = linkVal.toObject();
            const QString name = l.value(QStringLiteral("name")).toString();
            const QString directUrl = l.value(QStringLiteral("direct_asset_url")).toString();
            const QString fallbackUrl = l.value(QStringLiteral("url")).toString();
            const QString chosenUrl = directUrl.isEmpty() ? fallbackUrl : directUrl;

            if (matchesPrimaryAsset(layer, name) || matchesPrimaryAsset(layer, chosenUrl)) {
                info.primaryAsset.name =
                    name.isEmpty() ? QFileInfo(QUrl(chosenUrl).path()).fileName() : name;
                if (!info.primaryAsset.name.endsWith(QStringLiteral(".tar.gz"),
                                                     Qt::CaseInsensitive)) {
                    info.primaryAsset.name = QFileInfo(QUrl(chosenUrl).path()).fileName();
                }
                info.primaryAsset.downloadUrl = QUrl(chosenUrl);
                break;
            }
        }

        // Fallback to standard GitLab release download URL convention if links lack direct archive
        if (!info.primaryAsset.downloadUrl.isValid() && !info.tagName.isEmpty()) {
            const QString fileName =
                QStringLiteral("dxvk-gplasync-%1.tar.gz").arg(info.tagName);
            info.primaryAsset.name = fileName;
            info.primaryAsset.downloadUrl = QUrl(
                QStringLiteral("https://gitlab.com/Ph42oN/dxvk-gplasync/-/releases/%1/downloads/%2")
                    .arg(info.tagName, fileName));
        }

        if (!info.version.isEmpty() && info.primaryAsset.downloadUrl.isValid()) {
            out.append(std::move(info));
        }
    }
    return out;
}

void ReleaseManager::downloadAndExtract(const ReleaseInfo& release) {
    if (!release.primaryAsset.downloadUrl.isValid()) {
        emit downloadFinished(release.layer, release.version, false,
                              QStringLiteral("Release has no valid download URL."));
        return;
    }

    const QString archivesDir = m_cacheDir + QStringLiteral("/archives");
    QDir().mkpath(archivesDir);
    const QString safeName = sanitizeVersionName(release.primaryAsset.name);
    const QString archivePath = archivesDir + QLatin1Char('/') + safeName;

    QNetworkRequest req(release.primaryAsset.downloadUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Vulkanizator/%1").arg(QStringLiteral(VULKANIZATOR_VERSION)));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(120000);

    QNetworkReply* reply = m_network.get(req);
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, layer = release.layer, version = release.version](qint64 rec, qint64 tot) {
                emit downloadProgress(layer, version, rec, tot);
            });

    connect(reply, &QNetworkReply::finished, this, [this, reply, release, archivePath]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit downloadFinished(release.layer, release.version, false,
                                  QStringLiteral("Download failed: %1").arg(reply->errorString()));
            return;
        }

        QSaveFile out(archivePath);
        if (!out.open(QIODevice::WriteOnly)) {
            emit downloadFinished(release.layer, release.version, false,
                                  QStringLiteral("Failed to write archive: %1")
                                      .arg(out.errorString()));
            return;
        }
        out.write(reply->readAll());
        if (!out.commit()) {
            emit downloadFinished(release.layer, release.version, false,
                                  QStringLiteral("Failed to finalize downloaded archive."));
            return;
        }

        const QString destDir = versionCacheDir(release.layer, release.version);
        QDir(destDir).removeRecursively();
        const OperationResult ext = ArchiveExtractor::extract(archivePath, destDir);
        QFile::remove(archivePath);

        if (!ext.success) {
            QDir(destDir).removeRecursively();
            emit downloadFinished(release.layer, release.version, false, ext.message);
            return;
        }

        emit downloadFinished(release.layer, release.version, true,
                              QStringLiteral("Downloaded and cached %1 %2.")
                                  .arg(layerTypeToString(release.layer), release.version));
    });
}

} // namespace vkiz
