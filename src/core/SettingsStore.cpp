#include "core/SettingsStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace vkiz {

SettingsStore::SettingsStore(const QString& baseDir) {
    if (baseDir.isEmpty()) {
        m_baseDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    } else {
        m_baseDir = baseDir;
    }
    m_settingsPath = m_baseDir + QStringLiteral("/settings.json");
    m_installsPath = m_baseDir + QStringLiteral("/installs.json");
}

QString SettingsStore::syncedDatabasePath() const {
    return m_baseDir + QStringLiteral("/compatibility_db.json");
}

QString SettingsStore::normalizePathKey(const QString& path) {
    QString clean = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
#ifdef Q_OS_WIN
    clean = clean.toLower();
#endif
    return clean;
}

AppSettings SettingsStore::loadSettings() const {
    AppSettings s;
    s.cacheDir = m_baseDir + QStringLiteral("/cache");
    s.dbSyncUrl = QStringLiteral(VULKANIZATOR_DEFAULT_DB_URL);

    QFile file(m_settingsPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return s;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return s;
    }

    const QJsonObject obj = doc.object();
    for (const QJsonValue& v : obj.value(QStringLiteral("customScanDirs")).toArray()) {
        if (v.isString()) s.customScanDirs.append(v.toString());
    }
    for (const QJsonValue& v : obj.value(QStringLiteral("manualGameExecutables")).toArray()) {
        if (v.isString()) s.manualGameExecutables.append(v.toString());
    }

    const QString cache = obj.value(QStringLiteral("cacheDir")).toString();
    if (!cache.isEmpty()) s.cacheDir = cache;

    const QString syncUrl = obj.value(QStringLiteral("dbSyncUrl")).toString();
    const QString legacyPlaceholderUrl = QStringLiteral(
        "https://raw.githubusercontent.com/vulkanizator/vulkanizator/main/data/compatibility_db.json");
    if (!syncUrl.isEmpty() && syncUrl != legacyPlaceholderUrl) {
        s.dbSyncUrl = syncUrl;
    }

    const QString theme = obj.value(QStringLiteral("theme")).toString();
    if (!theme.isEmpty()) s.theme = theme;

    s.scanSteam = obj.value(QStringLiteral("scanSteam")).toBool(true);
    s.scanEpic = obj.value(QStringLiteral("scanEpic")).toBool(true);
    s.scanGog = obj.value(QStringLiteral("scanGog")).toBool(true);
    s.scanUbisoft = obj.value(QStringLiteral("scanUbisoft")).toBool(true);
    s.scanEaApp = obj.value(QStringLiteral("scanEaApp")).toBool(true);

    const QJsonObject selExes = obj.value(QStringLiteral("selectedExecutables")).toObject();
    for (auto it = selExes.constBegin(); it != selExes.constEnd(); ++it) {
        if (it.value().isString() && !it.value().toString().isEmpty()) {
            s.selectedExecutables.insert(it.key(), it.value().toString());
        }
    }

    const QJsonObject gameEnvs = obj.value(QStringLiteral("gameEnvVars")).toObject();
    for (auto it = gameEnvs.constBegin(); it != gameEnvs.constEnd(); ++it) {
        if (!it.value().isObject()) continue;
        QMap<QString, QString> envMap;
        const QJsonObject inner = it.value().toObject();
        for (auto eit = inner.constBegin(); eit != inner.constEnd(); ++eit) {
            if (eit.value().isString()) {
                envMap.insert(eit.key(), eit.value().toString());
            }
        }
        if (!envMap.isEmpty()) {
            s.gameEnvVars.insert(it.key(), std::move(envMap));
        }
    }

    return s;
}

bool SettingsStore::saveSettings(const AppSettings& settings) const {
    QDir().mkpath(m_baseDir);

    QJsonObject obj;
    QJsonArray scanDirs;
    for (const QString& d : settings.customScanDirs) scanDirs.append(d);
    obj.insert(QStringLiteral("customScanDirs"), scanDirs);

    QJsonArray manualGames;
    for (const QString& g : settings.manualGameExecutables) manualGames.append(g);
    obj.insert(QStringLiteral("manualGameExecutables"), manualGames);

    obj.insert(QStringLiteral("cacheDir"), settings.cacheDir);
    obj.insert(QStringLiteral("dbSyncUrl"), settings.dbSyncUrl);
    obj.insert(QStringLiteral("theme"), settings.theme);

    obj.insert(QStringLiteral("scanSteam"), settings.scanSteam);
    obj.insert(QStringLiteral("scanEpic"), settings.scanEpic);
    obj.insert(QStringLiteral("scanGog"), settings.scanGog);
    obj.insert(QStringLiteral("scanUbisoft"), settings.scanUbisoft);
    obj.insert(QStringLiteral("scanEaApp"), settings.scanEaApp);

    QJsonObject selExes;
    for (auto it = settings.selectedExecutables.constBegin();
         it != settings.selectedExecutables.constEnd(); ++it) {
        if (!it.key().isEmpty() && !it.value().isEmpty()) {
            selExes.insert(it.key(), it.value());
        }
    }
    obj.insert(QStringLiteral("selectedExecutables"), selExes);

    QJsonObject gameEnvs;
    for (auto it = settings.gameEnvVars.constBegin(); it != settings.gameEnvVars.constEnd(); ++it) {
        if (it.key().isEmpty() || it.value().isEmpty()) continue;
        QJsonObject inner;
        for (auto eit = it.value().constBegin(); eit != it.value().constEnd(); ++eit) {
            if (!eit.key().trimmed().isEmpty()) {
                inner.insert(eit.key().trimmed(), eit.value());
            }
        }
        if (!inner.isEmpty()) {
            gameEnvs.insert(it.key(), inner);
        }
    }
    obj.insert(QStringLiteral("gameEnvVars"), gameEnvs);

    QSaveFile file(m_settingsPath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return file.commit();
}

QMap<QString, InstalledLayerState> SettingsStore::loadInstalls() const {
    QMap<QString, InstalledLayerState> map;
    QFile file(m_installsPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return map;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return map;
    }

    const QJsonObject root = doc.object().value(QStringLiteral("installs")).toObject();
    for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
        if (it.value().isObject()) {
            map.insert(it.key(), InstalledLayerState::fromJson(it.value().toObject()));
        }
    }
    return map;
}

bool SettingsStore::saveInstalls(const QMap<QString, InstalledLayerState>& installs) const {
    QDir().mkpath(m_baseDir);

    QJsonObject installsObj;
    for (auto it = installs.constBegin(); it != installs.constEnd(); ++it) {
        installsObj.insert(it.key(), it.value().toJson());
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("installs"), installsObj);

    QSaveFile file(m_installsPath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool SettingsStore::findInstall(const QString& executablePath, InstalledLayerState& out) const {
    const auto all = loadInstalls();
    const QString key = normalizePathKey(executablePath);
    const auto it = all.constFind(key);
    if (it == all.constEnd()) {
        return false;
    }
    out = it.value();
    return true;
}

bool SettingsStore::findInstallInDirectory(const QString& dirPath, InstalledLayerState& out) const {
    if (dirPath.isEmpty()) {
        return false;
    }
    const QString targetDirKey = normalizePathKey(dirPath);
    const auto all = loadInstalls();
    for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
        const QString exeDirKey =
            normalizePathKey(QFileInfo(it.value().executablePath).absolutePath());
        if (exeDirKey == targetDirKey) {
            out = it.value();
            return true;
        }
    }
    return false;
}

bool SettingsStore::setInstall(const InstalledLayerState& state) const {
    auto all = loadInstalls();
    all.insert(normalizePathKey(state.executablePath), state);
    return saveInstalls(all);
}

bool SettingsStore::removeInstall(const QString& executablePath) const {
    auto all = loadInstalls();
    if (all.remove(normalizePathKey(executablePath)) == 0) {
        return true;
    }
    return saveInstalls(all);
}

bool SettingsStore::removeInstallsInDirectory(const QString& dirPath) const {
    if (dirPath.isEmpty()) {
        return true;
    }
    const QString targetDirKey = normalizePathKey(dirPath);
    auto all = loadInstalls();
    bool changed = false;
    for (auto it = all.begin(); it != all.end();) {
        const QString exeDirKey =
            normalizePathKey(QFileInfo(it.value().executablePath).absolutePath());
        if (exeDirKey == targetDirKey) {
            it = all.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    return changed ? saveInstalls(all) : true;
}

QString SettingsStore::selectedExecutableForGame(const QString& gameId) const {
    if (gameId.isEmpty()) {
        return {};
    }
    return loadSettings().selectedExecutables.value(gameId);
}

bool SettingsStore::setSelectedExecutableForGame(const QString& gameId,
                                                 const QString& executablePath) const {
    if (gameId.isEmpty()) {
        return false;
    }
    AppSettings s = loadSettings();
    if (executablePath.trimmed().isEmpty()) {
        s.selectedExecutables.remove(gameId);
    } else {
        s.selectedExecutables.insert(gameId, QDir::cleanPath(executablePath));
    }
    return saveSettings(s);
}

QMap<QString, QString> SettingsStore::envVarsForGame(const QString& gameId) const {
    if (gameId.isEmpty()) {
        return {};
    }
    return loadSettings().gameEnvVars.value(gameId);
}

bool SettingsStore::setEnvVarsForGame(const QString& gameId,
                                      const QMap<QString, QString>& envVars) const {
    if (gameId.isEmpty()) {
        return false;
    }
    AppSettings s = loadSettings();
    QMap<QString, QString> cleaned;
    for (auto it = envVars.constBegin(); it != envVars.constEnd(); ++it) {
        const QString k = it.key().trimmed();
        if (!k.isEmpty()) {
            cleaned.insert(k, it.value());
        }
    }
    if (cleaned.isEmpty()) {
        s.gameEnvVars.remove(gameId);
    } else {
        s.gameEnvVars.insert(gameId, cleaned);
    }
    return saveSettings(s);
}

} // namespace vkiz
