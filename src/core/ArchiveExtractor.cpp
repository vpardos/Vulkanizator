#include "core/ArchiveExtractor.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace vkiz {
namespace {

QString findTarExecutable() {
#ifdef Q_OS_WIN
    const QString sysTar = QStringLiteral("C:/Windows/System32/tar.exe");
    if (QFileInfo::exists(sysTar)) {
        return sysTar;
    }
#endif
    return QStandardPaths::findExecutable(QStringLiteral("tar"));
}

OperationResult validateTarEntries(const QString& tarExe, const QString& archivePath) {
    QProcess proc;
    proc.start(tarExe, {QStringLiteral("-tf"), archivePath});
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        return OperationResult::fail(QStringLiteral("Timed out while listing archive contents."));
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString err = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed();
        return OperationResult::fail(
            QStringLiteral("Failed to inspect archive '%1': %2").arg(archivePath, err));
    }

    const QString listing = QString::fromUtf8(proc.readAllStandardOutput());
    const QStringList lines = listing.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& rawLine : lines) {
        const QString entry = rawLine.trimmed();
        if (entry.isEmpty()) {
            continue;
        }
        if (!ArchiveExtractor::isSafeArchiveEntryPath(entry)) {
            return OperationResult::fail(
                QStringLiteral("Refusing archive containing unsafe path: '%1'").arg(entry));
        }
    }
    return OperationResult::ok();
}

OperationResult validateSevenZipEntries(const QString& sevenZipExe, const QString& archivePath) {
    QProcess proc;
    proc.start(sevenZipExe, {QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-ba"),
                             archivePath});
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        return OperationResult::fail(QStringLiteral("Timed out while listing 7z contents."));
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return OperationResult::fail(
            QStringLiteral("Failed to inspect 7z archive '%1'.").arg(archivePath));
    }

    const QString output = QString::fromUtf8(proc.readAllStandardOutput());
    for (const QString& line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.startsWith(QStringLiteral("Path = "))) {
            const QString entry = line.mid(7).trimmed();
            if (!entry.isEmpty() && !ArchiveExtractor::isSafeArchiveEntryPath(entry)) {
                return OperationResult::fail(
                    QStringLiteral("Refusing 7z archive containing unsafe path: '%1'").arg(entry));
            }
        }
    }
    return OperationResult::ok();
}

} // namespace

bool ArchiveExtractor::isSafeArchiveEntryPath(const QString& entryPath) {
    QString normalized = entryPath;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));

    if (normalized.isEmpty()) {
        return true;
    }
    // Reject Unix absolute paths, UNC paths, and Windows drive-letter paths (e.g. C:/...)
    if (normalized.startsWith(QLatin1Char('/')) || normalized.startsWith(QStringLiteral("//"))) {
        return false;
    }
    if (normalized.size() >= 2 && normalized[0].isLetter() && normalized[1] == QLatin1Char(':')) {
        return false;
    }

    const QStringList segments = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& seg : segments) {
        if (seg == QStringLiteral("..")) {
            return false;
        }
    }
    return true;
}

QString ArchiveExtractor::findSevenZipExecutable() {
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("7z"));
    if (!onPath.isEmpty()) {
        return onPath;
    }
    const QStringList candidates = {
        QStringLiteral("C:/Program Files/7-Zip/7z.exe"),
        QStringLiteral("C:/Program Files (x86)/7-Zip/7z.exe"),
    };
    for (const QString& c : candidates) {
        if (QFileInfo::exists(c)) {
            return c;
        }
    }
    return {};
}

OperationResult ArchiveExtractor::extract(const QString& archivePath, const QString& destDir) {
    const QFileInfo archiveInfo(archivePath);
    if (!archiveInfo.exists() || !archiveInfo.isFile()) {
        return OperationResult::fail(
            QStringLiteral("Archive file does not exist: '%1'").arg(archivePath));
    }

    QDir target(destDir);
    if (!target.exists() && !target.mkpath(QStringLiteral("."))) {
        return OperationResult::fail(
            QStringLiteral("Failed to create extraction directory: '%1'").arg(destDir));
    }

    const bool isSevenZip = archivePath.endsWith(QStringLiteral(".7z"), Qt::CaseInsensitive);
    const QString tarExe = findTarExecutable();

    if (!tarExe.isEmpty()) {
        const OperationResult check = validateTarEntries(tarExe, archivePath);
        if (check.success) {
            QProcess proc;
            proc.start(tarExe, {QStringLiteral("-xf"), archivePath, QStringLiteral("-C"), destDir});
            if (!proc.waitForFinished(180000)) {
                proc.kill();
                return OperationResult::fail(QStringLiteral("Archive extraction timed out."));
            }
            if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
                return OperationResult::ok(
                    QStringLiteral("Extracted '%1' successfully.").arg(archiveInfo.fileName()));
            }
            if (!isSevenZip) {
                const QString err = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed();
                return OperationResult::fail(
                    QStringLiteral("tar.exe extraction failed: %1").arg(err));
            }
        } else if (!isSevenZip) {
            return check;
        }
    }

    // Fallback to 7z.exe for .7z archives (e.g., older Windows 10 builds without libarchive 7z)
    if (isSevenZip) {
        const QString sevenZipExe = findSevenZipExecutable();
        if (sevenZipExe.isEmpty()) {
            return OperationResult::fail(
                QStringLiteral("Could not extract .7z archive with tar.exe, and 7-Zip (7z.exe) "
                               "was not found. Please install 7-Zip or update Windows."));
        }
        const OperationResult check = validateSevenZipEntries(sevenZipExe, archivePath);
        if (!check.success) {
            return check;
        }
        QProcess proc;
        proc.start(sevenZipExe,
                   {QStringLiteral("x"), QStringLiteral("-y"),
                    QStringLiteral("-o%1").arg(destDir), archivePath});
        if (!proc.waitForFinished(180000)) {
            proc.kill();
            return OperationResult::fail(QStringLiteral("7-Zip extraction timed out."));
        }
        if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
            return OperationResult::ok(
                QStringLiteral("Extracted '%1' using 7-Zip.").arg(archiveInfo.fileName()));
        }
        const QString err = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed();
        return OperationResult::fail(QStringLiteral("7-Zip extraction failed: %1").arg(err));
    }

    return OperationResult::fail(
        QStringLiteral("No suitable archive extractor (tar.exe) found on this system."));
}

} // namespace vkiz
