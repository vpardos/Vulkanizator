#include "core/LayerLogInspector.h"

#include "core/LayerInstaller.h"
#include "core/SettingsStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <algorithm>

namespace vkiz {
namespace {

bool isLayerLogFileName(const QString& fileName) {
    const QString lower = fileName.toLower();
    if (lower == QStringLiteral("zink_log.txt")) {
        return true;
    }
    if (!lower.endsWith(QStringLiteral(".log"))) {
        return false;
    }
    static const QStringList kSuffixes = {
        QStringLiteral("_dxgi.log"),
        QStringLiteral("_d3d8.log"),
        QStringLiteral("_d3d9.log"),
        QStringLiteral("_d3d10.log"),
        QStringLiteral("_d3d11.log"),
        QStringLiteral("_d3d12.log"),
    };
    for (const QString& s : kSuffixes) {
        if (lower.endsWith(s)) {
            return true;
        }
    }
    return lower.startsWith(QStringLiteral("dxvk")) ||
           lower.startsWith(QStringLiteral("vkd3d")) ||
           lower.contains(QStringLiteral("zink"));
}

void addHintUnique(QStringList& hints, const QString& hint) {
    if (!hints.contains(hint)) {
        hints.append(hint);
    }
}

} // namespace

QVector<LayerLogFile> LayerLogInspector::findLogsForGame(const GameEntry& game) {
    QStringList dirsToScan;
    if (const ExecutableInfo* exe = game.currentExecutable()) {
        if (!exe->absolutePath.isEmpty()) {
            dirsToScan.append(QDir::cleanPath(QFileInfo(exe->absolutePath).absolutePath()));
        }
    }
    if (!game.installDir.isEmpty()) {
        const QString cleanInstall = QDir::cleanPath(game.installDir);
        if (!dirsToScan.contains(cleanInstall, Qt::CaseInsensitive)) {
            dirsToScan.append(cleanInstall);
        }
    }

    QVector<LayerLogFile> logs;
    QSet<QString> seenPaths;

    for (const QString& dirPath : dirsToScan) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QFileInfoList entries = dir.entryInfoList(
            {QStringLiteral("*.log"), QStringLiteral("zink_log.txt")}, QDir::Files);
        for (const QFileInfo& fi : entries) {
            if (!isLayerLogFileName(fi.fileName())) {
                continue;
            }
            const QString key = SettingsStore::normalizePathKey(fi.absoluteFilePath());
            if (seenPaths.contains(key)) {
                continue;
            }
            seenPaths.insert(key);
            LayerLogFile lf;
            lf.absolutePath = QDir::cleanPath(fi.absoluteFilePath());
            lf.fileName = fi.fileName();
            lf.lastModified = fi.lastModified();
            lf.sizeBytes = fi.size();
            logs.append(std::move(lf));
        }
    }

    std::sort(logs.begin(), logs.end(), [](const LayerLogFile& a, const LayerLogFile& b) {
        return a.lastModified > b.lastModified;
    });
    return logs;
}

LayerLogAnalysis LayerLogInspector::inspectLogFile(const QString& filePath, qint64 maxTailBytes) {
    LayerLogAnalysis out;
    const QFileInfo fi(filePath);
    out.filePath = QDir::cleanPath(fi.absoluteFilePath());
    out.fileName = fi.fileName();

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        out.errors.append(QStringLiteral("Failed to open log file: %1").arg(file.errorString()));
        return out;
    }

    const qint64 size = file.size();
    if (maxTailBytes > 0 && size > maxTailBytes) {
        file.seek(size - maxTailBytes);
        out.truncated = true;
    }

    const QString text = QString::fromUtf8(file.readAll());
    out.tailContent = text;

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const QString lower = line.toLower();

        const bool isError = lower.startsWith(QStringLiteral("err:")) ||
                             lower.contains(QStringLiteral("skipping: device does not support")) ||
                             lower.contains(QStringLiteral("no adapters found")) ||
                             lower.contains(QStringLiteral("failed to initialize"));
        const bool isWarning = lower.startsWith(QStringLiteral("warn:"));

        if (isError && out.errors.size() < 40) {
            out.errors.append(line);
        } else if (isWarning && out.warnings.size() < 40) {
            out.warnings.append(line);
        }

        if (lower.contains(QStringLiteral("vk_khr_load_store_op_none")) ||
            lower.contains(QStringLiteral("khrloadstoreopnone"))) {
            addHintUnique(out.diagnosticHints,
                          QStringLiteral("Your GPU driver is missing VK_KHR_load_store_op_none "
                                         "required by DXVK 3.x. Update your GPU driver (NVIDIA "
                                         "575+ recommended), or switch to DXVK v2.3.x / v2.4.x."));
        }
        if (lower.contains(QStringLiteral("no adapters found"))) {
            addHintUnique(out.diagnosticHints,
                          QStringLiteral("DXVK rejected all available Vulkan adapters. Check "
                                         "the driver warnings above or update your GPU drivers."));
        }
        if (lower.contains(QStringLiteral("vulkan-1.dll")) &&
            (lower.contains(QStringLiteral("failed")) ||
             lower.contains(QStringLiteral("not found")) ||
             lower.contains(QStringLiteral("could not")))) {
            addHintUnique(out.diagnosticHints,
                          QStringLiteral("The Vulkan runtime loader (vulkan-1.dll) could not be "
                                         "loaded. Reinstall or update your GPU graphics drivers."));
        }
        if (lower.contains(QStringLiteral("failed to create")) &&
            lower.contains(QStringLiteral("device"))) {
            addHintUnique(out.diagnosticHints,
                          QStringLiteral("Vulkan device creation failed. Your driver may be too "
                                         "old for this translation layer version."));
        }
    }

    return out;
}

OperationResult LayerLogInspector::clearLogsForGame(const GameEntry& game) {
    const QVector<LayerLogFile> logs = findLogsForGame(game);
    if (logs.isEmpty()) {
        return OperationResult::ok(QStringLiteral("No translation layer logs found to delete."));
    }

    int deletedCount = 0;
    QStringList warnings;
    for (const LayerLogFile& lf : logs) {
        const QString dirPath = QFileInfo(lf.absolutePath).absolutePath();
        if (LayerInstaller::isProtectedSystemDirectory(dirPath)) {
            warnings.append(
                QStringLiteral("Skipped protected system directory: '%1'.").arg(lf.absolutePath));
            continue;
        }
        if (QFile::remove(lf.absolutePath)) {
            ++deletedCount;
        } else {
            warnings.append(QStringLiteral("Could not delete '%1'.").arg(lf.absolutePath));
        }
    }

    return OperationResult::ok(
        QStringLiteral("Removed %1 translation layer log file(s).").arg(deletedCount), warnings);
}

} // namespace vkiz
