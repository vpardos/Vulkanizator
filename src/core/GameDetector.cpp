#include "core/GameDetector.h"

#include "core/LayerInstaller.h"
#include "core/PeInspector.h"
#include "core/SteamVdfParser.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <algorithm>

namespace vkiz {
namespace {

bool isSteamUtilityApp(const QString& name) {
    const QString lower = name.toLower();
    return lower.startsWith(QStringLiteral("steamworks common redistributables")) ||
           lower.startsWith(QStringLiteral("proton ")) ||
           lower.startsWith(QStringLiteral("steam linux runtime")) ||
           lower.startsWith(QStringLiteral("steamvr"));
}

int scoreExecutable(const ExecutableInfo& info, const QString& preferredExe,
                    const QString& gameTitle) {
    int score = 0;
    const QString lowerName = info.fileName.toLower();
    QString lowerPath = info.absolutePath.toLower();
    lowerPath.replace(QLatin1Char('\\'), QLatin1Char('/'));

    if (!preferredExe.isEmpty() && lowerName == preferredExe.toLower()) {
        score += 1000;
    }
    if (!info.detectedApis.isEmpty()) {
        score += 200;
    } else if (info.fileSize > 0 && info.fileSize < 2 * 1024 * 1024) {
        // Small executables with zero graphics imports are usually UE/game bootstrappers
        score -= 90;
    }
    if (info.architecture == Architecture::X64) {
        score += 20;
    }
    const bool isUnrealShipping =
        lowerName.endsWith(QStringLiteral("-win64-shipping.exe")) ||
        lowerName.endsWith(QStringLiteral("-win32-shipping.exe")) ||
        lowerPath.contains(QStringLiteral("/binaries/win64/")) ||
        lowerPath.contains(QStringLiteral("/binaries/win32/"));
    if (isUnrealShipping) {
        score += 160;
    } else if (lowerName.contains(QStringLiteral("shipping"))) {
        score += 80;
    } else if (lowerPath.contains(QStringLiteral("/bin/x64/")) ||
               lowerPath.contains(QStringLiteral("/bin/win_x64/")) ||
               lowerPath.contains(QStringLiteral("/x64/"))) {
        score += 40;
    }

    if (lowerName.contains(QStringLiteral("launcher")) ||
        lowerName.contains(QStringLiteral("config")) ||
        lowerName.contains(QStringLiteral("settings")) ||
        lowerName.contains(QStringLiteral("bootstrap"))) {
        score -= 120;
    }
    if (lowerName.contains(QStringLiteral("benchmark")) ||
        lowerName.contains(QStringLiteral("server"))) {
        score -= 80;
    }

    QString normTitle = gameTitle.toLower();
    static const QRegularExpression kNonAlnum(QStringLiteral("[^a-z0-9]"));
    normTitle.remove(kNonAlnum);
    QString normExe = QFileInfo(lowerName).completeBaseName();
    normExe.remove(kNonAlnum);
    if (!normTitle.isEmpty() && !normExe.isEmpty() &&
        (normTitle.contains(normExe) || normExe.contains(normTitle))) {
        score += 80;
    }

    // Prefer larger executables slightly (caps at +30 for >= 30 MB)
    const int sizeMb = static_cast<int>(std::min<qint64>(30, info.fileSize / (1024 * 1024)));
    score += sizeMb;
    return score;
}

} // namespace

GameDetector::GameDetector(const CompatibilityDatabase& db, const AntiCheatDetector& acDetector,
                           const SettingsStore& settingsStore)
    : m_db(db), m_acDetector(acDetector), m_settingsStore(settingsStore) {}

QString GameDetector::findSteamInstallDir() {
#ifdef Q_OS_WIN
    const QStringList regKeys = {
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Valve\\Steam"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Valve\\Steam"),
    };
    for (const QString& key : regKeys) {
        QSettings settings(key, QSettings::NativeFormat);
        QString path = settings.value(QStringLiteral("SteamPath")).toString();
        if (path.isEmpty()) {
            path = settings.value(QStringLiteral("InstallPath")).toString();
        }
        if (!path.isEmpty() && QDir(path).exists()) {
            return QDir::cleanPath(path);
        }
    }
#endif
    const QStringList fallbacks = {
        QStringLiteral("C:/Program Files (x86)/Steam"),
        QStringLiteral("C:/Program Files/Steam"),
    };
    for (const QString& fb : fallbacks) {
        if (QDir(fb).exists()) {
            return fb;
        }
    }
    return {};
}

QString GameDetector::defaultEpicManifestsDir() {
    return QStringLiteral("C:/ProgramData/Epic/EpicGamesLauncher/Data/Manifests");
}

bool GameDetector::isIgnoredExecutableName(const QString& fileName) {
    const QString lower = fileName.toLower();
    static const QStringList kExact = {
        QStringLiteral("dxsetup.exe"),
        QStringLiteral("crashreportclient.exe"),
        QStringLiteral("crashsender1400.exe"),
        QStringLiteral("crs-handler.exe"),
        QStringLiteral("beservice.exe"),
        QStringLiteral("beservice_x64.exe"),
        QStringLiteral("easyanticheat_setup.exe"),
        QStringLiteral("easyanticheat_eos.exe"),
        QStringLiteral("easyanticheat_eos_setup.exe"),
        QStringLiteral("dotnetfx35.exe"),
        QStringLiteral("oalinst.exe"),
        QStringLiteral("physx.exe"),
        QStringLiteral("vc_redist.x64.exe"),
        QStringLiteral("vc_redist.x86.exe"),
        QStringLiteral("vcredist_x64.exe"),
        QStringLiteral("vcredist_x86.exe"),
        QStringLiteral("quicksfv.exe"),
        QStringLiteral("7z.exe"),
        QStringLiteral("zfgamebrowser.exe"),
    };
    if (kExact.contains(lower)) {
        return true;
    }

    static const QStringList kPrefixes = {
        QStringLiteral("unins"),
        QStringLiteral("vcredist"),
        QStringLiteral("vc_redist"),
        QStringLiteral("ueprereqsetup"),
        QStringLiteral("unitycrashhandler"),
        QStringLiteral("crashreport"),
        QStringLiteral("installscript"),
        QStringLiteral("dxwebsetup"),
        QStringLiteral("ndp"),
    };
    for (const QString& prefix : kPrefixes) {
        if (lower.startsWith(prefix)) {
            return true;
        }
    }
    return false;
}

QVector<ExecutableInfo> GameDetector::findCandidateExecutables(const QString& rootDir,
                                                               const QString& preferredExe) const {
    QVector<ExecutableInfo> results;
    const QDir root(rootDir);
    if (!root.exists()) {
        return results;
    }

    auto walk = [&](auto&& self, const QString& currentDir, int depth) -> void {
        if (depth > 5) {
            return;
        }
        QDir dir(currentDir);
        const QFileInfoList entries =
            dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo& entry : entries) {
            if (entry.isSymLink()) {
                continue;
            }
            if (entry.isDir()) {
                const QString dLower = entry.fileName().toLower();
                if (dLower == QStringLiteral("_commonredist") ||
                    dLower == QStringLiteral("redist") ||
                    dLower == QStringLiteral("directx") ||
                    dLower == QStringLiteral("vcredist") ||
                    dLower == QStringLiteral("easyanticheat") ||
                    dLower == QStringLiteral("battleye") ||
                    dLower == QStringLiteral("soundtrack") ||
                    dLower == QStringLiteral("bonus")) {
                    continue;
                }
                self(self, entry.absoluteFilePath(), depth + 1);
            } else if (entry.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0) {
                if (isIgnoredExecutableName(entry.fileName())) {
                    continue;
                }
                results.append(PeInspector::inspectExecutable(entry.absoluteFilePath()));
            }
        }
    };

    walk(walk, root.absolutePath(), 0);

    std::sort(results.begin(), results.end(), [&](const ExecutableInfo& a, const ExecutableInfo& b) {
        return scoreExecutable(a, preferredExe, root.dirName()) >
               scoreExecutable(b, preferredExe, root.dirName());
    });
    return results;
}

void GameDetector::pickDefaultExecutable(GameEntry& game, const QString& preferredExe,
                                         const QString& rememberedPath) const {
    if (game.executables.isEmpty()) {
        game.selectedExecutable.clear();
        return;
    }

    // Check if any executable matches the DB recommended list
    QString dbPreferred = preferredExe;
    if (dbPreferred.isEmpty() && game.hasCompatibilityEntry &&
        !game.compatibility.executables.isEmpty()) {
        dbPreferred = game.compatibility.executables.first();
    }

    std::sort(game.executables.begin(), game.executables.end(),
              [&](const ExecutableInfo& a, const ExecutableInfo& b) {
                  return scoreExecutable(a, dbPreferred, game.title) >
                         scoreExecutable(b, dbPreferred, game.title);
              });

    if (!rememberedPath.isEmpty()) {
        const QString rememberedKey = SettingsStore::normalizePathKey(rememberedPath);
        for (const ExecutableInfo& info : game.executables) {
            if (SettingsStore::normalizePathKey(info.absolutePath) == rememberedKey) {
                game.selectedExecutable = info.absolutePath;
                return;
            }
        }
    }

    game.selectedExecutable = game.executables.first().absolutePath;
}

void GameDetector::enrichGame(GameEntry& game) const {
    game.antiCheatFindings = m_acDetector.scanDirectory(game.installDir);

    if (const CompatibilityEntry* entry = m_db.matchGame(game)) {
        game.hasCompatibilityEntry = true;
        game.compatibility = *entry;
    } else {
        game.hasCompatibilityEntry = false;
        game.compatibility = CompatibilityEntry{};
    }

    InstalledLayerState state;
    if (!game.selectedExecutable.isEmpty() &&
        m_settingsStore.findInstall(game.selectedExecutable, state)) {
        game.hasInstalledLayer = true;
        game.installedLayer = state;
    } else if (!game.selectedExecutable.isEmpty() &&
               m_settingsStore.findInstallInDirectory(
                   QFileInfo(game.selectedExecutable).absolutePath(), state)) {
        game.hasInstalledLayer = true;
        game.installedLayer = state;
    } else {
        game.hasInstalledLayer = false;
        game.installedLayer = InstalledLayerState{};
        // Also check any non-selected executable belonging to this game
        for (const ExecutableInfo& info : game.executables) {
            if (m_settingsStore.findInstall(info.absolutePath, state)) {
                game.selectedExecutable = info.absolutePath;
                game.hasInstalledLayer = true;
                game.installedLayer = state;
                break;
            }
        }
    }

    if (game.hasInstalledLayer) {
        game.integrity = LayerInstaller::verifyInstallation(game.installedLayer);
    } else {
        game.integrity = LayerIntegrityReport{};
    }

    const QString exeDir =
        game.selectedExecutable.isEmpty()
            ? game.installDir
            : QFileInfo(game.selectedExecutable).absolutePath();
    QStringList externalDlls;
    for (const QString& p : LayerInstaller::findLayerFilesInDirectory(exeDir, false)) {
        externalDlls.append(QFileInfo(p).fileName());
    }
    game.detectedExternalLayerFiles = externalDlls;
}

QVector<LauncherGameRecord> GameDetector::discoverGogRecords() const {
    if (m_hasGogOverride) {
        return m_gogOverride;
    }
    QVector<LauncherGameRecord> out;
#ifdef Q_OS_WIN
    QSet<QString> seenDirs;
    const QStringList roots = {
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\GOG.com\\Games"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\GOG.com\\Games"),
    };
    for (const QString& rootKey : roots) {
        QSettings reg(rootKey, QSettings::NativeFormat);
        for (const QString& gameId : reg.childGroups()) {
            reg.beginGroup(gameId);
            const QString title = reg.value(QStringLiteral("gameName")).toString().trimmed();
            const QString path = QDir::cleanPath(reg.value(QStringLiteral("path")).toString());
            const QString exe = reg.value(QStringLiteral("exe")).toString();
            reg.endGroup();

            if (path.isEmpty() || !QDir(path).exists()) {
                continue;
            }
            const QString dirKey = SettingsStore::normalizePathKey(path);
            if (seenDirs.contains(dirKey)) {
                continue;
            }
            seenDirs.insert(dirKey);

            LauncherGameRecord rec;
            rec.id = QStringLiteral("gog:%1").arg(gameId);
            rec.title = title.isEmpty() ? QDir(path).dirName() : title;
            rec.source = GameSource::Gog;
            rec.installDir = path;
            rec.preferredExe = QFileInfo(exe).fileName();
            out.append(std::move(rec));
        }
    }
#endif
    return out;
}

QVector<LauncherGameRecord> GameDetector::discoverUbisoftRecords() const {
    if (m_hasUbisoftOverride) {
        return m_ubisoftOverride;
    }
    QVector<LauncherGameRecord> out;
#ifdef Q_OS_WIN
    QSet<QString> seenDirs;
    const QStringList roots = {
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher\\Installs"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Ubisoft\\Launcher\\Installs"),
    };
    for (const QString& rootKey : roots) {
        QSettings reg(rootKey, QSettings::NativeFormat);
        for (const QString& installId : reg.childGroups()) {
            reg.beginGroup(installId);
            const QString path =
                QDir::cleanPath(reg.value(QStringLiteral("InstallDir")).toString());
            reg.endGroup();

            if (path.isEmpty() || !QDir(path).exists()) {
                continue;
            }
            const QString dirKey = SettingsStore::normalizePathKey(path);
            if (seenDirs.contains(dirKey)) {
                continue;
            }
            seenDirs.insert(dirKey);

            LauncherGameRecord rec;
            rec.id = QStringLiteral("ubisoft:%1").arg(installId);
            rec.title = QDir(path).dirName();
            rec.source = GameSource::Ubisoft;
            rec.installDir = path;
            out.append(std::move(rec));
        }
    }
#endif
    return out;
}

QVector<LauncherGameRecord> GameDetector::discoverEaRecords() const {
    if (m_hasEaOverride) {
        return m_eaOverride;
    }
    QVector<LauncherGameRecord> out;
#ifdef Q_OS_WIN
    QSet<QString> seenDirs;
    const QStringList roots = {
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\EA Games"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\EA Games"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Electronic Arts"),
    };
    for (const QString& rootKey : roots) {
        QSettings reg(rootKey, QSettings::NativeFormat);
        for (const QString& group : reg.childGroups()) {
            reg.beginGroup(group);
            QString path = reg.value(QStringLiteral("Install Dir")).toString();
            if (path.isEmpty()) {
                path = reg.value(QStringLiteral("InstallDir")).toString();
            }
            const QString displayName =
                reg.value(QStringLiteral("DisplayName")).toString().trimmed();
            reg.endGroup();

            path = QDir::cleanPath(path);
            if (path.isEmpty() || !QDir(path).exists()) {
                continue;
            }
            const QString dirKey = SettingsStore::normalizePathKey(path);
            if (seenDirs.contains(dirKey)) {
                continue;
            }
            seenDirs.insert(dirKey);

            LauncherGameRecord rec;
            rec.id = QStringLiteral("ea:%1").arg(dirKey);
            rec.title = displayName.isEmpty() ? group : displayName;
            rec.source = GameSource::EaApp;
            rec.installDir = path;
            out.append(std::move(rec));
        }
    }

    const QDir defaultEaDir(QStringLiteral("C:/Program Files/EA Games"));
    if (defaultEaDir.exists()) {
        const QFileInfoList subdirs =
            defaultEaDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo& sub : subdirs) {
            const QString path = QDir::cleanPath(sub.absoluteFilePath());
            const QString dirKey = SettingsStore::normalizePathKey(path);
            if (seenDirs.contains(dirKey)) {
                continue;
            }
            seenDirs.insert(dirKey);

            LauncherGameRecord rec;
            rec.id = QStringLiteral("ea:%1").arg(dirKey);
            rec.title = sub.fileName();
            rec.source = GameSource::EaApp;
            rec.installDir = path;
            out.append(std::move(rec));
        }
    }
#endif
    return out;
}

QVector<GameEntry> GameDetector::materializeLauncherRecords(
    const QVector<LauncherGameRecord>& records) const {
    QVector<GameEntry> games;
    const AppSettings settings = m_settingsStore.loadSettings();
    for (const LauncherGameRecord& rec : records) {
        if (rec.installDir.isEmpty() || !QDir(rec.installDir).exists()) {
            continue;
        }
        GameEntry game;
        game.id = rec.id;
        game.title = rec.title.isEmpty() ? QDir(rec.installDir).dirName() : rec.title;
        game.source = rec.source;
        game.installDir = QDir::cleanPath(rec.installDir);
        game.executables = findCandidateExecutables(game.installDir, rec.preferredExe);
        if (game.executables.isEmpty()) {
            continue;
        }
        enrichGame(game);
        pickDefaultExecutable(game, rec.preferredExe, settings.selectedExecutables.value(game.id));
        if (game.hasCompatibilityEntry && !game.compatibility.title.isEmpty() &&
            game.source == GameSource::Ubisoft) {
            game.title = game.compatibility.title;
        }
        games.append(std::move(game));
    }
    return games;
}

QVector<GameEntry> GameDetector::detectGogGames() const {
    return materializeLauncherRecords(discoverGogRecords());
}

QVector<GameEntry> GameDetector::detectUbisoftGames() const {
    return materializeLauncherRecords(discoverUbisoftRecords());
}

QVector<GameEntry> GameDetector::detectEaAppGames() const {
    return materializeLauncherRecords(discoverEaRecords());
}

QVector<GameEntry> GameDetector::detectSteamGames() const {
    QVector<GameEntry> games;
    const QString steamRoot =
        m_steamRootOverride.isEmpty() ? findSteamInstallDir() : m_steamRootOverride;
    if (steamRoot.isEmpty()) {
        return games;
    }

    QStringList libraryPaths;
    libraryPaths.append(QDir::cleanPath(steamRoot));

    const QString libVdfPath = steamRoot + QStringLiteral("/steamapps/libraryfolders.vdf");
    VdfNode libRoot;
    if (SteamVdfParser::parseFile(libVdfPath, libRoot)) {
        const VdfNode* foldersNode = libRoot.child(QStringLiteral("libraryfolders"));
        if (!foldersNode) {
            foldersNode = &libRoot;
        }
        for (auto it = foldersNode->children.constBegin(); it != foldersNode->children.constEnd();
             ++it) {
            if (it.value().isObject) {
                const QString p = it.value().stringValue(QStringLiteral("path"));
                if (!p.isEmpty()) {
                    const QString clean = QDir::cleanPath(p);
                    if (!libraryPaths.contains(clean, Qt::CaseInsensitive)) {
                        libraryPaths.append(clean);
                    }
                }
            }
        }
    }

    QSet<QString> seenAppIds;
    for (const QString& libPath : libraryPaths) {
        const QDir steamAppsDir(libPath + QStringLiteral("/steamapps"));
        if (!steamAppsDir.exists()) {
            continue;
        }
        const QFileInfoList manifests = steamAppsDir.entryInfoList(
            {QStringLiteral("appmanifest_*.acf")}, QDir::Files | QDir::Readable);
        for (const QFileInfo& mf : manifests) {
            VdfNode doc;
            if (!SteamVdfParser::parseFile(mf.absoluteFilePath(), doc)) {
                continue;
            }
            const VdfNode* appState = doc.child(QStringLiteral("appstate"));
            if (!appState) {
                continue;
            }

            const QString appId = appState->stringValue(QStringLiteral("appid"));
            const QString name = appState->stringValue(QStringLiteral("name"));
            const QString installSubdir = appState->stringValue(QStringLiteral("installdir"));
            if (appId.isEmpty() || name.isEmpty() || installSubdir.isEmpty()) {
                continue;
            }
            if (seenAppIds.contains(appId) || isSteamUtilityApp(name)) {
                continue;
            }

            const QString installDir =
                QDir::cleanPath(steamAppsDir.absolutePath() + QStringLiteral("/common/") +
                                installSubdir);
            if (!QDir(installDir).exists()) {
                continue;
            }

            seenAppIds.insert(appId);
            GameEntry game;
            game.id = QStringLiteral("steam:%1").arg(appId);
            game.title = name;
            game.source = GameSource::Steam;
            game.steamAppId = appId;
            game.installDir = installDir;
            game.executables = findCandidateExecutables(installDir);
            enrichGame(game);
            pickDefaultExecutable(game);
            if (!game.selectedExecutable.isEmpty()) {
                InstalledLayerState st;
                if (m_settingsStore.findInstall(game.selectedExecutable, st)) {
                    game.hasInstalledLayer = true;
                    game.installedLayer = st;
                }
            }
            games.append(std::move(game));
        }
    }

    return games;
}

QVector<GameEntry> GameDetector::detectEpicGames() const {
    QVector<GameEntry> games;
    const QString manifestsDirPath =
        m_epicManifestsOverride.isEmpty() ? defaultEpicManifestsDir() : m_epicManifestsOverride;
    const QDir manifestsDir(manifestsDirPath);
    if (!manifestsDir.exists()) {
        return games;
    }

    QSet<QString> seenApps;
    const QFileInfoList items =
        manifestsDir.entryInfoList({QStringLiteral("*.item")}, QDir::Files | QDir::Readable);
    for (const QFileInfo& item : items) {
        QFile file(item.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject()) {
            continue;
        }
        const QJsonObject obj = doc.object();
        const QString displayName = obj.value(QStringLiteral("DisplayName")).toString();
        const QString installLocation = obj.value(QStringLiteral("InstallLocation")).toString();
        const QString appName = obj.value(QStringLiteral("AppName")).toString();
        const QString launchExe = obj.value(QStringLiteral("LaunchExecutable")).toString();

        if (displayName.isEmpty() || installLocation.isEmpty() || appName.isEmpty()) {
            continue;
        }
        if (seenApps.contains(appName) || !QDir(installLocation).exists()) {
            continue;
        }

        seenApps.insert(appName);
        GameEntry game;
        game.id = QStringLiteral("epic:%1").arg(appName);
        game.title = displayName;
        game.source = GameSource::Epic;
        game.epicAppName = appName;
        game.installDir = QDir::cleanPath(installLocation);

        const QString preferredFileName = QFileInfo(launchExe).fileName();
        game.executables = findCandidateExecutables(game.installDir, preferredFileName);
        enrichGame(game);
        pickDefaultExecutable(game, preferredFileName);
        games.append(std::move(game));
    }

    return games;
}

QVector<GameEntry> GameDetector::detectCustomFolderGames(const QStringList& folders) const {
    QVector<GameEntry> games;
    for (const QString& folder : folders) {
        const QDir root(folder);
        if (!root.exists()) {
            continue;
        }
        const QFileInfoList subdirs =
            root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
        for (const QFileInfo& sub : subdirs) {
            QVector<ExecutableInfo> exes = findCandidateExecutables(sub.absoluteFilePath());
            if (exes.isEmpty()) {
                continue;
            }
            GameEntry game;
            game.id = QStringLiteral("custom:%1").arg(
                SettingsStore::normalizePathKey(sub.absoluteFilePath()));
            game.title = sub.fileName();
            game.source = GameSource::CustomFolder;
            game.installDir = QDir::cleanPath(sub.absoluteFilePath());
            game.executables = std::move(exes);
            enrichGame(game);
            pickDefaultExecutable(game);
            games.append(std::move(game));
        }
    }
    return games;
}

GameEntry GameDetector::createManualGame(const QString& executablePath) const {
    const QFileInfo fi(executablePath);
    GameEntry game;
    game.id = QStringLiteral("manual:%1").arg(SettingsStore::normalizePathKey(executablePath));
    game.title = fi.completeBaseName();
    game.source = GameSource::Manual;
    game.installDir = QDir::cleanPath(fi.absolutePath());
    game.selectedExecutable = QDir::cleanPath(fi.absoluteFilePath());
    game.executables.append(PeInspector::inspectExecutable(fi.absoluteFilePath()));
    enrichGame(game);
    if (game.hasCompatibilityEntry && !game.compatibility.title.isEmpty()) {
        game.title = game.compatibility.title;
    }
    return game;
}

QVector<GameEntry> GameDetector::detectAll(const ScanProgressCallback& progressCallback,
                                            const std::atomic_bool* cancelFlag) const {
    struct CandidateGame {
        QString id;
        QString title;
        GameSource source = GameSource::Manual;
        QString steamAppId;
        QString epicAppName;
        QString installDir;
        QString preferredExe;
        QString manualExePath;
    };

    auto reportProgress = [&](const QString& msg, int done, int total) {
        if (progressCallback) {
            progressCallback(msg, done, total);
        }
    };
    auto isCancelled = [&]() { return cancelFlag && cancelFlag->load(); };

    // Phase 1: Fast manifest & directory discovery (no PE parsing or deep anti-cheat scans yet)
    QVector<CandidateGame> candidates;
    QSet<QString> seenDirs;

    auto addCandidate = [&](CandidateGame&& c) {
        const QString key = SettingsStore::normalizePathKey(c.installDir);
        if (!seenDirs.contains(key)) {
            seenDirs.insert(key);
            candidates.append(std::move(c));
        }
    };

    const AppSettings settings = m_settingsStore.loadSettings();

    if (settings.scanSteam && !isCancelled()) {
        reportProgress(QStringLiteral("Discovering Steam games..."), 0, 0);
        const QString steamRoot =
            m_steamRootOverride.isEmpty() ? findSteamInstallDir() : m_steamRootOverride;
        if (!steamRoot.isEmpty() && !isCancelled()) {
            QStringList libraryPaths;
            libraryPaths.append(QDir::cleanPath(steamRoot));

            const QString libVdfPath = steamRoot + QStringLiteral("/steamapps/libraryfolders.vdf");
            VdfNode libRoot;
            if (SteamVdfParser::parseFile(libVdfPath, libRoot)) {
                const VdfNode* foldersNode = libRoot.child(QStringLiteral("libraryfolders"));
                if (!foldersNode) {
                    foldersNode = &libRoot;
                }
                for (auto it = foldersNode->children.constBegin();
                     it != foldersNode->children.constEnd(); ++it) {
                    if (it.value().isObject) {
                        const QString p = it.value().stringValue(QStringLiteral("path"));
                        if (!p.isEmpty()) {
                            const QString clean = QDir::cleanPath(p);
                            if (!libraryPaths.contains(clean, Qt::CaseInsensitive)) {
                                libraryPaths.append(clean);
                            }
                        }
                    }
                }
            }

            QSet<QString> seenAppIds;
            for (const QString& libPath : libraryPaths) {
                if (isCancelled()) break;
                const QDir steamAppsDir(libPath + QStringLiteral("/steamapps"));
                if (!steamAppsDir.exists()) continue;

                const QFileInfoList manifests = steamAppsDir.entryInfoList(
                    {QStringLiteral("appmanifest_*.acf")}, QDir::Files | QDir::Readable);
                for (const QFileInfo& mf : manifests) {
                    if (isCancelled()) break;
                    VdfNode doc;
                    if (!SteamVdfParser::parseFile(mf.absoluteFilePath(), doc)) continue;
                    const VdfNode* appState = doc.child(QStringLiteral("appstate"));
                    if (!appState) continue;

                    const QString appId = appState->stringValue(QStringLiteral("appid"));
                    const QString name = appState->stringValue(QStringLiteral("name"));
                    const QString installSubdir =
                        appState->stringValue(QStringLiteral("installdir"));
                    if (appId.isEmpty() || name.isEmpty() || installSubdir.isEmpty()) continue;
                    if (seenAppIds.contains(appId) || isSteamUtilityApp(name)) continue;

                    const QString installDir = QDir::cleanPath(
                        steamAppsDir.absolutePath() + QStringLiteral("/common/") + installSubdir);
                    if (!QDir(installDir).exists()) continue;

                    seenAppIds.insert(appId);
                    CandidateGame c;
                    c.id = QStringLiteral("steam:%1").arg(appId);
                    c.title = name;
                    c.source = GameSource::Steam;
                    c.steamAppId = appId;
                    c.installDir = installDir;
                    addCandidate(std::move(c));
                }
            }
        }
    }

    if (settings.scanEpic && !isCancelled()) {
        reportProgress(QStringLiteral("Discovering Epic Games..."), 0, 0);
        const QString manifestsDirPath =
            m_epicManifestsOverride.isEmpty() ? defaultEpicManifestsDir() : m_epicManifestsOverride;
        const QDir manifestsDir(manifestsDirPath);
        if (manifestsDir.exists() && !isCancelled()) {
            QSet<QString> seenApps;
            const QFileInfoList items = manifestsDir.entryInfoList({QStringLiteral("*.item")},
                                                                   QDir::Files | QDir::Readable);
            for (const QFileInfo& item : items) {
                if (isCancelled()) break;
                QFile file(item.absoluteFilePath());
                if (!file.open(QIODevice::ReadOnly)) continue;
                const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
                if (!doc.isObject()) continue;
                const QJsonObject obj = doc.object();
                const QString displayName = obj.value(QStringLiteral("DisplayName")).toString();
                const QString installLocation =
                    obj.value(QStringLiteral("InstallLocation")).toString();
                const QString appName = obj.value(QStringLiteral("AppName")).toString();
                const QString launchExe = obj.value(QStringLiteral("LaunchExecutable")).toString();
                if (displayName.isEmpty() || installLocation.isEmpty() || appName.isEmpty())
                    continue;
                if (seenApps.contains(appName) || !QDir(installLocation).exists()) continue;

                seenApps.insert(appName);
                CandidateGame c;
                c.id = QStringLiteral("epic:%1").arg(appName);
                c.title = displayName;
                c.source = GameSource::Epic;
                c.epicAppName = appName;
                c.installDir = QDir::cleanPath(installLocation);
                c.preferredExe = QFileInfo(launchExe).fileName();
                addCandidate(std::move(c));
            }
        }
    }

    auto appendLauncherRecords = [&](const QVector<LauncherGameRecord>& records) {
        for (const LauncherGameRecord& rec : records) {
            if (isCancelled()) break;
            if (rec.installDir.isEmpty() || !QDir(rec.installDir).exists()) continue;
            CandidateGame c;
            c.id = rec.id;
            c.title = rec.title.isEmpty() ? QDir(rec.installDir).dirName() : rec.title;
            c.source = rec.source;
            c.installDir = QDir::cleanPath(rec.installDir);
            c.preferredExe = rec.preferredExe;
            addCandidate(std::move(c));
        }
    };

    if (settings.scanGog && !isCancelled()) {
        reportProgress(QStringLiteral("Discovering GOG Galaxy games..."), 0, 0);
        appendLauncherRecords(discoverGogRecords());
    }
    if (settings.scanUbisoft && !isCancelled()) {
        reportProgress(QStringLiteral("Discovering Ubisoft Connect games..."), 0, 0);
        appendLauncherRecords(discoverUbisoftRecords());
    }
    if (settings.scanEaApp && !isCancelled()) {
        reportProgress(QStringLiteral("Discovering EA App games..."), 0, 0);
        appendLauncherRecords(discoverEaRecords());
    }

    if (!settings.customScanDirs.isEmpty() && !isCancelled()) {
        reportProgress(QStringLiteral("Discovering custom folders..."), 0, 0);
        for (const QString& folder : settings.customScanDirs) {
            if (isCancelled()) break;
            const QDir root(folder);
            if (!root.exists()) continue;
            const QFileInfoList subdirs =
                root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
            for (const QFileInfo& sub : subdirs) {
                CandidateGame c;
                c.id = QStringLiteral("custom:%1").arg(
                    SettingsStore::normalizePathKey(sub.absoluteFilePath()));
                c.title = sub.fileName();
                c.source = GameSource::CustomFolder;
                c.installDir = QDir::cleanPath(sub.absoluteFilePath());
                addCandidate(std::move(c));
            }
        }
    }

    for (const QString& exePath : settings.manualGameExecutables) {
        if (isCancelled()) break;
        const QFileInfo fi(exePath);
        if (!fi.exists()) continue;
        CandidateGame c;
        c.id = QStringLiteral("manual:%1").arg(SettingsStore::normalizePathKey(exePath));
        c.title = fi.completeBaseName();
        c.source = GameSource::Manual;
        c.installDir = QDir::cleanPath(fi.absolutePath());
        c.manualExePath = QDir::cleanPath(fi.absoluteFilePath());
        addCandidate(std::move(c));
    }

    // Phase 2: Inspect executables, anti-cheat signatures, DB matches, and installed layer state
    QVector<GameEntry> all;
    all.reserve(candidates.size());
    const int total = static_cast<int>(candidates.size());
    const QMap<QString, InstalledLayerState> installs = m_settingsStore.loadInstalls();

    for (int i = 0; i < total; ++i) {
        if (isCancelled()) {
            break;
        }
        const CandidateGame& c = candidates[i];
        reportProgress(
            QStringLiteral("Scanning (%1/%2): %3").arg(i + 1).arg(total).arg(c.title), i + 1,
            total);

        GameEntry game;
        game.id = c.id;
        game.title = c.title;
        game.source = c.source;
        game.steamAppId = c.steamAppId;
        game.epicAppName = c.epicAppName;
        game.installDir = c.installDir;

        if (c.source == GameSource::Manual) {
            game.selectedExecutable = c.manualExePath;
            game.executables.append(PeInspector::inspectExecutable(c.manualExePath));
        } else {
            game.executables = findCandidateExecutables(c.installDir, c.preferredExe);
            if ((c.source == GameSource::CustomFolder || c.source == GameSource::EaApp ||
                 c.source == GameSource::Ubisoft || c.source == GameSource::Gog) &&
                game.executables.isEmpty()) {
                continue;
            }
        }

        game.antiCheatFindings = m_acDetector.scanDirectory(game.installDir);
        if (const CompatibilityEntry* entry = m_db.matchGame(game)) {
            game.hasCompatibilityEntry = true;
            game.compatibility = *entry;
            if ((c.source == GameSource::Manual || c.source == GameSource::Ubisoft) &&
                !entry->title.isEmpty()) {
                game.title = entry->title;
            }
        }

        if (c.source != GameSource::Manual) {
            pickDefaultExecutable(game, c.preferredExe,
                                  settings.selectedExecutables.value(game.id));
        }

        // Attach installed layer state from preloaded map (avoids repeated disk reads)
        auto matchInstall = [&](const QString& exePath) -> bool {
            if (exePath.isEmpty()) return false;
            const auto it = installs.constFind(SettingsStore::normalizePathKey(exePath));
            if (it == installs.constEnd()) return false;
            game.hasInstalledLayer = true;
            game.installedLayer = it.value();
            return true;
        };

        auto matchInstallInDir = [&](const QString& dirPath) -> bool {
            if (dirPath.isEmpty()) return false;
            const QString targetDirKey = SettingsStore::normalizePathKey(dirPath);
            for (auto it = installs.constBegin(); it != installs.constEnd(); ++it) {
                const QString exeDirKey = SettingsStore::normalizePathKey(
                    QFileInfo(it.value().executablePath).absolutePath());
                if (exeDirKey == targetDirKey) {
                    game.hasInstalledLayer = true;
                    game.installedLayer = it.value();
                    return true;
                }
            }
            return false;
        };

        const QString selectedDir =
            game.selectedExecutable.isEmpty()
                ? game.installDir
                : QFileInfo(game.selectedExecutable).absolutePath();
        if (!matchInstall(game.selectedExecutable) && !matchInstallInDir(selectedDir)) {
            for (const ExecutableInfo& info : game.executables) {
                if (matchInstall(info.absolutePath)) {
                    game.selectedExecutable = info.absolutePath;
                    break;
                }
            }
        }

        if (game.hasInstalledLayer) {
            game.integrity = LayerInstaller::verifyInstallation(game.installedLayer);
        }

        const QString inspectDir =
            game.selectedExecutable.isEmpty()
                ? game.installDir
                : QFileInfo(game.selectedExecutable).absolutePath();
        QStringList externalDlls;
        for (const QString& p : LayerInstaller::findLayerFilesInDirectory(inspectDir, false)) {
            externalDlls.append(QFileInfo(p).fileName());
        }
        game.detectedExternalLayerFiles = externalDlls;

        all.append(std::move(game));
    }

    std::sort(all.begin(), all.end(), [](const GameEntry& a, const GameEntry& b) {
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });
    return all;
}

} // namespace vkiz
