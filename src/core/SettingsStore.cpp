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

} // namespace vkiz
