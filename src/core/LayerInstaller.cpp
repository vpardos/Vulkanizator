#include "core/LayerInstaller.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPair>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QSet>

namespace vkiz {
namespace {

bool copyWithBackup(const QString& srcPath, const QString& dstPath,
                    const QSet<QString>& alreadyTrackedKeys,
                    QMap<QString, QString>& backupFiles,
                    QMap<QString, QString>& installedFiles,
                    QString& errorOut) {
    if (!QFileInfo::exists(srcPath)) {
        errorOut = QStringLiteral("Source DLL not found: '%1'").arg(srcPath);
        return false;
    }

    const QString dstKey = SettingsStore::normalizePathKey(dstPath);
    if (QFileInfo::exists(dstPath)) {
        if (!alreadyTrackedKeys.contains(dstKey) && !backupFiles.contains(dstPath)) {
            const QString backupPath = dstPath + QLatin1String(LayerInstaller::kBackupSuffix);
            if (!QFileInfo::exists(backupPath)) {
                if (!QFile::rename(dstPath, backupPath)) {
                    errorOut = QStringLiteral("Failed to back up existing file '%1' to '%2'")
                                   .arg(dstPath, backupPath);
                    return false;
                }
                backupFiles.insert(dstPath, backupPath);
            } else {
                QFile::remove(dstPath);
            }
        } else {
            QFile::remove(dstPath);
        }
    }

    if (!QFile::copy(srcPath, dstPath)) {
        errorOut = QStringLiteral("Failed to copy '%1' to '%2'").arg(srcPath, dstPath);
        return false;
    }

    installedFiles.insert(dstPath, LayerInstaller::computeFileSha256(dstPath));
    return true;
}

QString findFileCaseInsensitive(const QString& dirPath, const QString& targetName) {
    const QDir dir(dirPath);
    if (!dir.exists()) {
        return {};
    }
    const QString lowerTarget = targetName.toLower();
    const QFileInfoList files = dir.entryInfoList(QDir::Files);
    for (const QFileInfo& fi : files) {
        if (fi.fileName().toLower() == lowerTarget) {
            return fi.absoluteFilePath();
        }
    }
    return {};
}

} // namespace

LayerInstaller::LayerInstaller(const SettingsStore& settingsStore)
    : m_settingsStore(settingsStore) {}

QString LayerInstaller::computeFileSha256(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash hasher(QCryptographicHash::Sha256);
    if (!hasher.addData(&file)) {
        return {};
    }
    return QString::fromLatin1(hasher.result().toHex());
}

bool LayerInstaller::isProtectedSystemDirectory(const QString& dirPath) {
    if (dirPath.trimmed().isEmpty()) {
        return true;
    }
    QString clean = QDir::cleanPath(QFileInfo(dirPath).absoluteFilePath());
    clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QString lower = clean.toLower();

    // Reject drive roots like "c:/" or "d:"
    if (lower.size() <= 3 && lower.size() >= 2 && lower[0].isLetter() &&
        lower[1] == QLatin1Char(':')) {
        return true;
    }
    if (lower == QStringLiteral("/")) {
        return true;
    }

    const QStringList protectedPrefixes = {
        QStringLiteral("c:/windows"),
        QStringLiteral("c:/system volume information"),
    };
    for (const QString& prefix : protectedPrefixes) {
        if (lower == prefix || lower.startsWith(prefix + QLatin1Char('/'))) {
            return true;
        }
    }
    return false;
}

QString LayerInstaller::resolveArchBinDir(const QString& layerCacheDir, Architecture arch) {
    if (layerCacheDir.isEmpty() || arch == Architecture::Unknown) {
        return {};
    }

    // DXVK / gplasync use "x32" for 32-bit; VKD3D-Proton and Mesa3D use "x86"
    const QStringList archFolderCandidates =
        (arch == Architecture::X64)
            ? QStringList{QStringLiteral("x64")}
            : QStringList{QStringLiteral("x32"), QStringLiteral("x86")};

    auto checkBase = [&](const QString& baseDir) -> QString {
        for (const QString& sub : archFolderCandidates) {
            const QString candidate = baseDir + QLatin1Char('/') + sub;
            if (QDir(candidate).exists()) {
                return QDir::cleanPath(candidate);
            }
        }
        return {};
    };

    // 1. Root level (e.g., Mesa3D mesa-dist-win)
    if (const QString hit = checkBase(layerCacheDir); !hit.isEmpty()) {
        return hit;
    }

    // 2. Single nested archive directory (e.g., dxvk-2.4.1/x64, vkd3d-proton-2.13/x86)
    const QDir root(layerCacheDir);
    const QFileInfoList subdirs =
        root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& sub : subdirs) {
        if (const QString hit = checkBase(sub.absoluteFilePath()); !hit.isEmpty()) {
            return hit;
        }
    }

    return {};
}

QString LayerInstaller::buildSteamZinkLaunchOptions() {
    return QStringLiteral(
        "cmd /c \"set GALLIUM_DRIVER=zink&&set MESA_LOADER_DRIVER_OVERRIDE=zink&&%command%\"");
}

QString LayerInstaller::buildDxvkConfContent(const InstallOptions& options) {
    QStringList lines;
    lines << QStringLiteral("# Generated by Vulkanizator");
    if (options.enableAsync) {
        lines << QStringLiteral("dxvk.enableAsync = true");
    }
    if (options.enableGpl) {
        lines << QStringLiteral("dxvk.enableGraphicsPipelineLibrary = Auto");
    }
    if (!options.customDxvkConfLines.trimmed().isEmpty()) {
        lines << options.customDxvkConfLines.trimmed();
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

QString LayerInstaller::buildZinkBatchContent(const QString& exeFileName) {
    QStringList lines;
    lines << QStringLiteral("@echo off");
    lines << QStringLiteral("REM Generated by Vulkanizator - Launch game using Mesa3D Zink");
    lines << QStringLiteral("setlocal");
    lines << QStringLiteral("set GALLIUM_DRIVER=zink");
    lines << QStringLiteral("set MESA_LOADER_DRIVER_OVERRIDE=zink");
    lines << QStringLiteral("start \"\" \"%~dp0%1\" %*").arg(exeFileName);
    lines << QStringLiteral("endlocal");
    return lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

OperationResult LayerInstaller::launchWithZink(const GameEntry& game) {
    const ExecutableInfo* exe = game.currentExecutable();
    if (!exe || !QFileInfo::exists(exe->absolutePath)) {
        return OperationResult::fail(QStringLiteral("Game executable not found."));
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("GALLIUM_DRIVER"), QStringLiteral("zink"));
    env.insert(QStringLiteral("MESA_LOADER_DRIVER_OVERRIDE"), QStringLiteral("zink"));

    QProcess proc;
    proc.setProgram(exe->absolutePath);
    proc.setWorkingDirectory(QFileInfo(exe->absolutePath).absolutePath());
    proc.setProcessEnvironment(env);

    if (!proc.startDetached()) {
        return OperationResult::fail(
            QStringLiteral("Failed to launch '%1' with Zink environment variables.")
                .arg(exe->fileName));
    }
    return OperationResult::ok(QStringLiteral("Launched '%1' with Zink.").arg(exe->fileName));
}

OperationResult LayerInstaller::removeTrackedFiles(const InstalledLayerState& state,
                                                   bool restoreBackups,
                                                   bool removeGeneratedConfig) const {
    QStringList warnings;

    // Delete installed DLLs
    for (auto it = state.installedFiles.constBegin(); it != state.installedFiles.constEnd(); ++it) {
        if (QFileInfo::exists(it.key()) && !QFile::remove(it.key())) {
            warnings.append(QStringLiteral("Could not delete '%1'.").arg(it.key()));
        }
    }

    // Delete generated helper files (e.g., Zink .bat, dxvk.conf)
    for (const QString& gen : state.generatedFiles) {
        if (!removeGeneratedConfig &&
            gen.endsWith(QStringLiteral("dxvk.conf"), Qt::CaseInsensitive)) {
            continue;
        }
        if (QFileInfo::exists(gen) && !QFile::remove(gen)) {
            warnings.append(QStringLiteral("Could not delete generated file '%1'.").arg(gen));
        }
    }

    // Restore original backups
    if (restoreBackups) {
        for (auto it = state.backupFiles.constBegin(); it != state.backupFiles.constEnd(); ++it) {
            const QString origPath = it.key();
            const QString backupPath = it.value();
            if (!QFileInfo::exists(backupPath)) {
                continue;
            }
            if (QFileInfo::exists(origPath)) {
                QFile::remove(origPath);
            }
            if (!QFile::rename(backupPath, origPath)) {
                warnings.append(QStringLiteral("Could not restore backup '%1' to '%2'.")
                                    .arg(backupPath, origPath));
            }
        }
    }

    return OperationResult::ok(QStringLiteral("Cleaned up tracked files."), warnings);
}

OperationResult LayerInstaller::install(GameEntry& game, const InstallOptions& options) const {
    const ExecutableInfo* exe = game.currentExecutable();
    if (!exe || exe->absolutePath.isEmpty()) {
        return OperationResult::fail(QStringLiteral("No target executable selected."));
    }

    const QFileInfo exeInfo(exe->absolutePath);
    if (!exeInfo.exists()) {
        return OperationResult::fail(
            QStringLiteral("Executable does not exist: '%1'").arg(exe->absolutePath));
    }

    const QString targetDir = QDir::cleanPath(exeInfo.absolutePath());
    if (isProtectedSystemDirectory(targetDir)) {
        return OperationResult::fail(
            QStringLiteral("Refusing to modify protected system directory: '%1'").arg(targetDir));
    }

    if (game.isAntiCheatBlocked() && !options.allowAntiCheatOverride) {
        return OperationResult::fail(QStringLiteral(
            "Installation blocked: this game is flagged for anti-cheat protection. "
            "Installing custom graphics DLLs can result in account bans or launch failures."));
    }

    if (exe->architecture == Architecture::Unknown) {
        return OperationResult::fail(QStringLiteral(
            "Could not determine CPU architecture (x86/x64) of '%1'.").arg(exe->fileName));
    }

    const QString layerBinDir = resolveArchBinDir(options.layerCacheDir, exe->architecture);
    if (layerBinDir.isEmpty()) {
        return OperationResult::fail(
            QStringLiteral("Could not find %1 binaries in cached layer folder '%2'.")
                .arg(architectureToString(exe->architecture), options.layerCacheDir));
    }

    // Build list of (srcPath, dstFileName) pairs to copy
    QVector<QPair<QString, QString>> copyPlan;
    QStringList warnings;

    auto addRequired = [&](const QString& binDir, const QString& dllName) -> bool {
        const QString found = findFileCaseInsensitive(binDir, dllName);
        if (found.isEmpty()) {
            return false;
        }
        copyPlan.append({found, dllName});
        return true;
    };

    if (options.layer == LayerType::Dxvk || options.layer == LayerType::DxvkGplAsync) {
        if (options.installD3d8) {
            if (!addRequired(layerBinDir, QStringLiteral("d3d8.dll"))) {
                warnings.append(QStringLiteral("d3d8.dll not present in this DXVK version (requires DXVK 2.4+)."));
            }
        }
        if (options.installD3d9 && !addRequired(layerBinDir, QStringLiteral("d3d9.dll"))) {
            return OperationResult::fail(QStringLiteral("Missing d3d9.dll in cached DXVK archive."));
        }
        if (options.installD3d10And11) {
            if (!addRequired(layerBinDir, QStringLiteral("d3d10core.dll"))) {
                return OperationResult::fail(
                    QStringLiteral("Missing d3d10core.dll in cached DXVK archive."));
            }
            if (!addRequired(layerBinDir, QStringLiteral("d3d11.dll"))) {
                return OperationResult::fail(
                    QStringLiteral("Missing d3d11.dll in cached DXVK archive."));
            }
        }
        if (options.installDxgi && !addRequired(layerBinDir, QStringLiteral("dxgi.dll"))) {
            return OperationResult::fail(QStringLiteral("Missing dxgi.dll in cached DXVK archive."));
        }
    } else if (options.layer == LayerType::Vkd3dProton) {
        if (!addRequired(layerBinDir, QStringLiteral("d3d12.dll"))) {
            return OperationResult::fail(
                QStringLiteral("Missing d3d12.dll in cached VKD3D-Proton archive."));
        }
        if (!addRequired(layerBinDir, QStringLiteral("d3d12core.dll"))) {
            return OperationResult::fail(
                QStringLiteral("Missing d3d12core.dll in cached VKD3D-Proton archive."));
        }

        // CRITICAL: VKD3D-Proton on Windows requires dxgi.dll from DXVK/gplasync.
        const QString dxvkBinDir = resolveArchBinDir(options.pairedDxvkCacheDir, exe->architecture);
        if (dxvkBinDir.isEmpty()) {
            return OperationResult::fail(QStringLiteral(
                "VKD3D-Proton requires dxgi.dll from DXVK. Selected DXVK cache folder is missing "
                "or lacks %1 binaries.").arg(architectureToString(exe->architecture)));
        }
        if (!addRequired(dxvkBinDir, QStringLiteral("dxgi.dll"))) {
            return OperationResult::fail(
                QStringLiteral("Missing dxgi.dll in paired DXVK folder '%1'.").arg(dxvkBinDir));
        }
    } else if (options.layer == LayerType::Zink) {
        if (!addRequired(layerBinDir, QStringLiteral("opengl32.dll"))) {
            return OperationResult::fail(
                QStringLiteral("Missing opengl32.dll in cached Mesa3D archive."));
        }
        if (!addRequired(layerBinDir, QStringLiteral("libgallium_wgl.dll"))) {
            return OperationResult::fail(
                QStringLiteral("Missing libgallium_wgl.dll in cached Mesa3D archive."));
        }
        // Optional in newer Mesa3D builds (may be merged into opengl32/libgallium_wgl)
        addRequired(layerBinDir, QStringLiteral("libglapi.dll"));
    }

    if (copyPlan.isEmpty()) {
        return OperationResult::fail(QStringLiteral("No DLLs were selected for installation."));
    }

    // Track any pre-existing Vulkanizator backups/files when updating
    QSet<QString> alreadyTrackedKeys;
    InstalledLayerState newState;
    newState.executablePath = QDir::cleanPath(exe->absolutePath);
    newState.layer = options.layer;
    newState.version = options.version;
    newState.architecture = exe->architecture;
    newState.installedAt = QDateTime::currentDateTimeUtc();

    if (options.layer == LayerType::Vkd3dProton) {
        newState.hasPairedDxvk = true;
        newState.pairedDxvkLayer = options.pairedDxvkLayer;
        newState.pairedDxvkVersion = options.pairedDxvkVersion;
    }

    if (game.hasInstalledLayer) {
        newState.backupFiles = game.installedLayer.backupFiles;
        for (auto it = game.installedLayer.installedFiles.constBegin();
             it != game.installedLayer.installedFiles.constEnd(); ++it) {
            alreadyTrackedKeys.insert(SettingsStore::normalizePathKey(it.key()));
        }
    }

    // Perform copy with backup
    for (const auto& pair : copyPlan) {
        const QString dstPath = QDir::cleanPath(targetDir + QLatin1Char('/') + pair.second);
        QString copyErr;
        if (!copyWithBackup(pair.first, dstPath, alreadyTrackedKeys, newState.backupFiles,
                            newState.installedFiles, copyErr)) {
            return OperationResult::fail(copyErr);
        }
    }

    // Optional dxvk.conf
    if (options.writeDxvkConf && options.layer != LayerType::Zink) {
        const QString confPath = QDir::cleanPath(targetDir + QStringLiteral("/dxvk.conf"));
        const bool exists = QFileInfo::exists(confPath);
        if (!exists || !options.preserveExistingDxvkConf) {
            QSaveFile confFile(confPath);
            if (confFile.open(QIODevice::WriteOnly)) {
                confFile.write(buildDxvkConfContent(options).toUtf8());
                if (confFile.commit()) {
                    newState.generatedFiles.append(confPath);
                }
            }
        } else if (game.hasInstalledLayer && game.installedLayer.generatedFiles.contains(confPath)) {
            newState.generatedFiles.append(confPath);
        }
    }

    // Optional Zink launcher batch script
    if (options.layer == LayerType::Zink && options.createZinkLauncherScript) {
        const QString batPath = QDir::cleanPath(
            targetDir + QLatin1Char('/') + QLatin1String(kZinkLauncherScriptName));
        QSaveFile batFile(batPath);
        if (batFile.open(QIODevice::WriteOnly)) {
            batFile.write(buildZinkBatchContent(exe->fileName).toUtf8());
            if (batFile.commit()) {
                newState.generatedFiles.append(batPath);
            }
        }
    }

    if (!m_settingsStore.setInstall(newState)) {
        warnings.append(QStringLiteral("Installed files, but failed to persist installs.json."));
    }

    game.hasInstalledLayer = true;
    game.installedLayer = newState;
    game.detectedExternalLayerFiles.clear();

    return OperationResult::ok(
        QStringLiteral("Installed %1 %2 (%3 files) to '%4'.")
            .arg(layerTypeToString(options.layer), options.version)
            .arg(newState.installedFiles.size())
            .arg(targetDir),
        warnings);
}

OperationResult LayerInstaller::update(GameEntry& game, const InstallOptions& options) const {
    if (!game.hasInstalledLayer) {
        return install(game, options);
    }

    const InstalledLayerState previous = game.installedLayer;
    // Remove previous DLLs WITHOUT restoring backups so existing .vulkanizator.bak stay intact
    const OperationResult clean =
        removeTrackedFiles(previous, /*restoreBackups=*/false,
                           /*removeGeneratedConfig=*/!options.preserveExistingDxvkConf);

    OperationResult res = install(game, options);
    res.warnings.append(clean.warnings);
    return res;
}

OperationResult LayerInstaller::uninstall(GameEntry& game) const {
    if (!game.hasInstalledLayer) {
        return OperationResult::fail(QStringLiteral("No Vulkanizator-managed layer is installed."));
    }

    const ExecutableInfo* exe = game.currentExecutable();
    if (exe && isProtectedSystemDirectory(QFileInfo(exe->absolutePath).absolutePath())) {
        return OperationResult::fail(QStringLiteral("Refusing to modify protected system path."));
    }

    const InstalledLayerState state = game.installedLayer;
    const OperationResult clean =
        removeTrackedFiles(state, /*restoreBackups=*/true, /*removeGeneratedConfig=*/true);

    m_settingsStore.removeInstall(state.executablePath);
    game.hasInstalledLayer = false;
    game.installedLayer = InstalledLayerState{};
    const QString targetDir = exe ? QFileInfo(exe->absolutePath).absolutePath() : game.installDir;
    QStringList remaining;
    for (const QString& p : findLayerFilesInDirectory(targetDir, false)) {
        remaining.append(QFileInfo(p).fileName());
    }
    game.detectedExternalLayerFiles = remaining;

    return OperationResult::ok(
        QStringLiteral("Uninstalled %1 %2 and restored original files.")
            .arg(layerTypeToString(state.layer), state.version),
        clean.warnings);
}

QStringList LayerInstaller::findLayerFilesInDirectory(const QString& dirPath,
                                                      bool includeArtifacts) {
    QStringList results;
    const QDir dir(dirPath);
    if (dirPath.isEmpty() || !dir.exists()) {
        return results;
    }

    static const QSet<QString> kLayerDlls = {
        QStringLiteral("d3d8.dll"),
        QStringLiteral("d3d9.dll"),
        QStringLiteral("d3d10core.dll"),
        QStringLiteral("d3d11.dll"),
        QStringLiteral("d3d12.dll"),
        QStringLiteral("d3d12core.dll"),
        QStringLiteral("dxgi.dll"),
        QStringLiteral("opengl32.dll"),
        QStringLiteral("libgallium_wgl.dll"),
        QStringLiteral("libglapi.dll"),
    };
    static const QSet<QString> kExactArtifacts = {
        QStringLiteral("dxvk.conf"),
        QStringLiteral("launch_vulkanizator_zink.bat"),
        QStringLiteral("vkd3d-proton.cache"),
        QStringLiteral("vkd3d-proton.cache.write"),
        QStringLiteral("zink_log.txt"),
    };
    static const QStringList kLogSuffixes = {
        QStringLiteral("_dxgi.log"),
        QStringLiteral("_d3d8.log"),
        QStringLiteral("_d3d9.log"),
        QStringLiteral("_d3d10.log"),
        QStringLiteral("_d3d11.log"),
        QStringLiteral("_d3d12.log"),
    };

    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo& fi : entries) {
        const QString lower = fi.fileName().toLower();
        bool match = kLayerDlls.contains(lower);
        if (!match && includeArtifacts) {
            if (kExactArtifacts.contains(lower) ||
                lower.endsWith(QStringLiteral(".dxvk-cache")) ||
                lower.endsWith(QLatin1String(kBackupSuffix))) {
                match = true;
            } else if (lower.endsWith(QStringLiteral(".log"))) {
                if (lower.startsWith(QStringLiteral("dxvk")) ||
                    lower.startsWith(QStringLiteral("vkd3d"))) {
                    match = true;
                } else {
                    for (const QString& suf : kLogSuffixes) {
                        if (lower.endsWith(suf)) {
                            match = true;
                            break;
                        }
                    }
                }
            }
        }
        if (match) {
            results.append(QDir::cleanPath(fi.absoluteFilePath()));
        }
    }

    results.sort(Qt::CaseInsensitive);
    return results;
}

OperationResult LayerInstaller::cleanGameDirectory(GameEntry& game) const {
    const ExecutableInfo* exe = game.currentExecutable();
    const QString targetDir =
        (exe && !exe->absolutePath.isEmpty())
            ? QDir::cleanPath(QFileInfo(exe->absolutePath).absolutePath())
            : QDir::cleanPath(game.installDir);

    if (targetDir.isEmpty() || !QDir(targetDir).exists()) {
        return OperationResult::fail(QStringLiteral("Target game directory does not exist."));
    }
    if (isProtectedSystemDirectory(targetDir)) {
        return OperationResult::fail(
            QStringLiteral("Refusing to clean protected system directory: '%1'").arg(targetDir));
    }

    QStringList warnings;
    int restoredCount = 0;
    int deletedCount = 0;
    const QString backupSuffix = QLatin1String(kBackupSuffix);

    // 1. Restore any tracked or discovered .vulkanizator.bak backups first
    QMap<QString, QString> backupsToRestore;
    if (game.hasInstalledLayer) {
        backupsToRestore = game.installedLayer.backupFiles;
    }
    const QStringList candidates = findLayerFilesInDirectory(targetDir, /*includeArtifacts=*/true);
    for (const QString& path : candidates) {
        if (path.endsWith(backupSuffix, Qt::CaseInsensitive)) {
            const QString origPath = path.left(path.size() - backupSuffix.size());
            if (!backupsToRestore.contains(origPath)) {
                backupsToRestore.insert(origPath, path);
            }
        }
    }

    QSet<QString> handledPaths;
    for (auto it = backupsToRestore.constBegin(); it != backupsToRestore.constEnd(); ++it) {
        const QString origPath = QDir::cleanPath(it.key());
        const QString bakPath = QDir::cleanPath(it.value());
        if (!QFileInfo::exists(bakPath)) {
            continue;
        }
        if (isProtectedSystemDirectory(QFileInfo(origPath).absolutePath())) {
            warnings.append(QStringLiteral("Skipped protected path '%1'.").arg(origPath));
            continue;
        }
        if (QFileInfo::exists(origPath) && !QFile::remove(origPath)) {
            warnings.append(QStringLiteral("Could not replace '%1' with backup.").arg(origPath));
            continue;
        }
        if (QFile::rename(bakPath, origPath)) {
            ++restoredCount;
            handledPaths.insert(SettingsStore::normalizePathKey(origPath));
            handledPaths.insert(SettingsStore::normalizePathKey(bakPath));
        } else {
            warnings.append(
                QStringLiteral("Could not restore backup '%1' to '%2'.").arg(bakPath, origPath));
        }
    }

    // 2. Collect remaining layer DLLs, configs, scripts, caches, and logs to delete
    QSet<QString> toDeleteKeys;
    QStringList toDeletePaths;
    auto addDelete = [&](const QString& p) {
        const QString clean = QDir::cleanPath(p);
        const QString key = SettingsStore::normalizePathKey(clean);
        if (handledPaths.contains(key) || toDeleteKeys.contains(key)) {
            return;
        }
        if (isProtectedSystemDirectory(QFileInfo(clean).absolutePath())) {
            return;
        }
        toDeleteKeys.insert(key);
        toDeletePaths.append(clean);
    };

    for (const QString& p : candidates) {
        if (!p.endsWith(backupSuffix, Qt::CaseInsensitive)) {
            addDelete(p);
        }
    }
    if (game.hasInstalledLayer) {
        for (auto it = game.installedLayer.installedFiles.constBegin();
             it != game.installedLayer.installedFiles.constEnd(); ++it) {
            addDelete(it.key());
        }
        for (const QString& g : game.installedLayer.generatedFiles) {
            addDelete(g);
        }
    }

    for (const QString& path : toDeletePaths) {
        if (!QFileInfo::exists(path)) {
            continue;
        }
        if (QFile::remove(path)) {
            ++deletedCount;
        } else {
            warnings.append(QStringLiteral("Could not delete '%1'.").arg(path));
        }
    }

    m_settingsStore.removeInstallsInDirectory(targetDir);
    game.hasInstalledLayer = false;
    game.installedLayer = InstalledLayerState{};
    game.detectedExternalLayerFiles.clear();

    QString summary = QStringLiteral("Cleaned '%1': removed %2 file(s)").arg(targetDir).arg(deletedCount);
    if (restoredCount > 0) {
        summary += QStringLiteral(" and restored %1 backup(s)").arg(restoredCount);
    }
    summary += QLatin1Char('.');
    return OperationResult::ok(summary, warnings);
}

} // namespace vkiz
