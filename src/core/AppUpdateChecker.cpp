#include "core/AppUpdateChecker.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace vkiz {
namespace {

struct ParsedVersion {
    int major = 0;
    int minor = 0;
    int patch = 0;
    bool hasPrerelease = false;
    QString prerelease;
    bool valid = false;
};

ParsedVersion parseSemver(const QString& raw) {
    static const QRegularExpression kRe(
        QStringLiteral("^[vV]?([0-9]+)(?:\\.([0-9]+))?(?:\\.([0-9]+))?(?:-([0-9A-Za-z.-]+))?"));
    ParsedVersion pv;
    const QRegularExpressionMatch m = kRe.match(raw.trimmed());
    if (!m.hasMatch()) {
        return pv;
    }
    pv.valid = true;
    pv.major = m.captured(1).toInt();
    pv.minor = m.captured(2).isEmpty() ? 0 : m.captured(2).toInt();
    pv.patch = m.captured(3).isEmpty() ? 0 : m.captured(3).toInt();
    if (!m.captured(4).isEmpty()) {
        pv.hasPrerelease = true;
        pv.prerelease = m.captured(4);
    }
    return pv;
}

} // namespace

AppUpdateChecker::AppUpdateChecker(QObject* parent) : QObject(parent) {}

int AppUpdateChecker::compareVersions(const QString& a, const QString& b) {
    const ParsedVersion pa = parseSemver(a);
    const ParsedVersion pb = parseSemver(b);
    if (!pa.valid || !pb.valid) {
        return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive);
    }

    if (pa.major != pb.major) return pa.major < pb.major ? -1 : 1;
    if (pa.minor != pb.minor) return pa.minor < pb.minor ? -1 : 1;
    if (pa.patch != pb.patch) return pa.patch < pb.patch ? -1 : 1;

    // A stable release (no prerelease suffix) is newer than a matching prerelease
    if (pa.hasPrerelease != pb.hasPrerelease) {
        return pa.hasPrerelease ? -1 : 1;
    }
    if (pa.hasPrerelease) {
        const int cmp = pa.prerelease.compare(pb.prerelease, Qt::CaseInsensitive);
        return cmp < 0 ? -1 : (cmp > 0 ? 1 : 0);
    }
    return 0;
}

bool AppUpdateChecker::parseLatestReleaseJson(const QByteArray& json,
                                              const QString& currentVersion,
                                              AppUpdateInfo& outInfo,
                                              QString* errorMessage) {
    outInfo = AppUpdateInfo{};
    outInfo.currentVersion = currentVersion;

    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorMessage) {
            *errorMessage =
                QStringLiteral("Invalid release JSON response: %1").arg(parseErr.errorString());
        }
        return false;
    }

    const QJsonObject obj = doc.object();
    const QString tag = obj.value(QStringLiteral("tag_name")).toString().trimmed();
    if (tag.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Release response is missing 'tag_name'.");
        }
        return false;
    }

    outInfo.latestVersion = tag;
    outInfo.releaseName = obj.value(QStringLiteral("name")).toString(tag);
    outInfo.releaseNotes = obj.value(QStringLiteral("body")).toString();
    outInfo.htmlUrl = QUrl(obj.value(QStringLiteral("html_url")).toString());
    outInfo.publishedAt = QDateTime::fromString(
        obj.value(QStringLiteral("published_at")).toString(), Qt::ISODate);
    outInfo.updateAvailable = (compareVersions(currentVersion, tag) < 0);

    for (const QJsonValue& assetVal : obj.value(QStringLiteral("assets")).toArray()) {
        if (!assetVal.isObject()) continue;
        const QJsonObject a = assetVal.toObject();
        const QString name = a.value(QStringLiteral("name")).toString().toLower();
        if (name.endsWith(QStringLiteral(".zip")) || name.endsWith(QStringLiteral(".exe"))) {
            outInfo.assetDownloadUrl =
                QUrl(a.value(QStringLiteral("browser_download_url")).toString());
            break;
        }
    }

    return true;
}

void AppUpdateChecker::checkForUpdates(const QUrl& apiUrl) {
    if (!apiUrl.isValid() ||
        (apiUrl.scheme() != QStringLiteral("https") && apiUrl.scheme() != QStringLiteral("http"))) {
        AppUpdateInfo info;
        info.currentVersion = QStringLiteral(VULKANIZATOR_VERSION);
        emit updateCheckFinished(info, QStringLiteral("Invalid update check URL."));
        return;
    }

    QNetworkRequest req(apiUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Vulkanizator/%1").arg(QStringLiteral(VULKANIZATOR_VERSION)));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(15000);

    QNetworkReply* reply = m_network.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        AppUpdateInfo info;
        info.currentVersion = QStringLiteral(VULKANIZATOR_VERSION);

        const int httpStatus =
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (httpStatus == 404) {
            info.noReleasesPublished = true;
            info.htmlUrl = QUrl(QStringLiteral(VULKANIZATOR_REPO_URL "/releases"));
            emit updateCheckFinished(info, {});
            return;
        }

        if (reply->error() != QNetworkReply::NoError) {
            emit updateCheckFinished(
                info,
                QStringLiteral("Update check failed: %1").arg(reply->errorString()));
            return;
        }

        QString err;
        if (!parseLatestReleaseJson(reply->readAll(), QStringLiteral(VULKANIZATOR_VERSION), info,
                                    &err)) {
            emit updateCheckFinished(info, err);
            return;
        }
        emit updateCheckFinished(info, {});
    });
}

} // namespace vkiz
