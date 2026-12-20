#include "core/CompatibilityDatabase.h"

#include <QCoreApplication>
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
#include <QStandardPaths>

namespace vkiz {

CompatibilityDatabase::CompatibilityDatabase(QObject* parent) : QObject(parent) {}

bool CompatibilityDatabase::loadFromFile(const QString& path, QString* errorMessage) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Failed to open compatibility database '%1': %2")
                                .arg(path, file.errorString());
        }
        return false;
    }

    const QByteArray bytes = file.readAll();
    file.close();
    if (!loadFromJsonBytes(bytes, errorMessage)) {
        return false;
    }
    m_sourcePath = path;
    return true;
}

bool CompatibilityDatabase::loadFromJsonBytes(const QByteArray& bytes, QString* errorMessage) {
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Invalid compatibility DB JSON: %1")
                                .arg(parseError.errorString());
        }
        return false;
    }

    const QJsonObject root = doc.object();
    const int schemaVersion = root.value(QStringLiteral("schemaVersion")).toInt(-1);
    if (schemaVersion != 1) {
        if (errorMessage) {
            *errorMessage =
                QStringLiteral("Unsupported compatibility DB schema version: %1").arg(schemaVersion);
        }
        return false;
    }

    const QJsonValue gamesVal = root.value(QStringLiteral("games"));
    if (!gamesVal.isArray()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Compatibility DB JSON missing 'games' array");
        }
        return false;
    }

    QVector<CompatibilityEntry> parsed;
    const QJsonArray arr = gamesVal.toArray();
    parsed.reserve(arr.size());
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        CompatibilityEntry entry = CompatibilityEntry::fromJson(val.toObject());
        if (!entry.id.isEmpty() && !entry.title.isEmpty()) {
            parsed.append(std::move(entry));
        }
    }

    m_entries = std::move(parsed);
    m_updatedAt = root.value(QStringLiteral("updatedAt")).toString();
    return true;
}

bool CompatibilityDatabase::loadDefault() {
    const QString appDataPath =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
        QStringLiteral("/compatibility_db.json");
    if (QFileInfo::exists(appDataPath) && loadFromFile(appDataPath)) {
        return true;
    }

    const QString exeDataPath =
        QCoreApplication::applicationDirPath() + QStringLiteral("/data/compatibility_db.json");
    if (QFileInfo::exists(exeDataPath) && loadFromFile(exeDataPath)) {
        return true;
    }

    return loadFromFile(QStringLiteral(":/data/compatibility_db.json"));
}

const CompatibilityEntry* CompatibilityDatabase::findBySteamAppId(const QString& appId) const {
    if (appId.isEmpty()) {
        return nullptr;
    }
    for (const CompatibilityEntry& entry : m_entries) {
        if (entry.steamAppId == appId) {
            return &entry;
        }
    }
    return nullptr;
}

const CompatibilityEntry* CompatibilityDatabase::findByExecutable(
    const QString& exeFileName) const {
    if (exeFileName.isEmpty()) {
        return nullptr;
    }
    const QString lower = exeFileName.toLower();
    for (const CompatibilityEntry& entry : m_entries) {
        for (const QString& exe : entry.executables) {
            if (exe.toLower() == lower) {
                return &entry;
            }
        }
    }
    return nullptr;
}

const CompatibilityEntry* CompatibilityDatabase::matchGame(const GameEntry& game) const {
    // 1. Steam AppID
    if (!game.steamAppId.isEmpty()) {
        if (const CompatibilityEntry* e = findBySteamAppId(game.steamAppId)) {
            return e;
        }
    }

    // 2. Epic AppName
    if (!game.epicAppName.isEmpty()) {
        for (const CompatibilityEntry& entry : m_entries) {
            if (!entry.epicAppName.isEmpty() &&
                entry.epicAppName.compare(game.epicAppName, Qt::CaseInsensitive) == 0) {
                return &entry;
            }
        }
    }

    // 3. Executable filename
    for (const ExecutableInfo& info : game.executables) {
        if (const CompatibilityEntry* e = findByExecutable(info.fileName)) {
            return e;
        }
    }

    // 4. Normalized title match
    const QString normGame = normalizeTitle(game.title);
    if (!normGame.isEmpty()) {
        for (const CompatibilityEntry& entry : m_entries) {
            if (normalizeTitle(entry.title) == normGame) {
                return &entry;
            }
        }
    }

    return nullptr;
}

void CompatibilityDatabase::syncFromUrl(const QUrl& url, const QString& savePath) {
    if (!url.isValid() || (url.scheme() != QStringLiteral("https") &&
                           url.scheme() != QStringLiteral("http"))) {
        emit syncFinished(false, QStringLiteral("Invalid database sync URL."));
        return;
    }

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Vulkanizator/%1").arg(QStringLiteral(VULKANIZATOR_VERSION)));
    request.setTransferTimeout(15000);

    QNetworkReply* reply = m_network.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, savePath]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit syncFinished(false, QStringLiteral("Database sync failed: %1")
                                         .arg(reply->errorString()));
            return;
        }

        const QByteArray payload = reply->readAll();
        QString validationError;
        CompatibilityDatabase tempDb;
        if (!tempDb.loadFromJsonBytes(payload, &validationError)) {
            emit syncFinished(false, QStringLiteral("Downloaded database rejected: %1")
                                         .arg(validationError));
            return;
        }

        const QFileInfo fi(savePath);
        QDir().mkpath(fi.absolutePath());
        QSaveFile out(savePath);
        if (!out.open(QIODevice::WriteOnly)) {
            emit syncFinished(false, QStringLiteral("Failed to save database: %1")
                                         .arg(out.errorString()));
            return;
        }
        out.write(payload);
        if (!out.commit()) {
            emit syncFinished(false, QStringLiteral("Failed to finalize saved database: %1")
                                         .arg(out.errorString()));
            return;
        }

        m_entries = std::move(tempDb.m_entries);
        m_updatedAt = tempDb.m_updatedAt;
        m_sourcePath = savePath;
        emit syncFinished(true, QStringLiteral("Database synced (%1 games, updated %2).")
                                    .arg(m_entries.size())
                                    .arg(m_updatedAt));
    });
}

QString CompatibilityDatabase::normalizeTitle(const QString& title) {
    static const QRegularExpression kNonAlnum(QStringLiteral("[^a-z0-9]+"));
    QString lower = title.toLower();
    lower.remove(kNonAlnum);
    return lower;
}

} // namespace vkiz
