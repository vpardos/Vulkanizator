#pragma once

/**
 * @file ArchiveExtractor.h
 * @brief Safe archive extraction wrapper supporting .tar.gz, .tar.zst, .zip, and .7z.
 *
 * Uses Windows built-in bsdtar (tar.exe) via QProcess argument lists and falls back to
 * 7z.exe for .7z archives on systems where tar.exe lacks 7z support. Validates archive
 * entry paths beforehand to prevent zip-slip path traversal.
 */

#include "core/Types.h"

#include <QString>

namespace vkiz {

/** @brief Safely extracts translation layer release archives into a destination folder. */
class ArchiveExtractor {
public:
    /**
     * @brief Extract archivePath into destDir.
     * @param archivePath Path to .tar.gz, .tar.zst, .zip, or .7z archive.
     * @param destDir Directory to extract into (created if missing).
     */
    static OperationResult extract(const QString& archivePath, const QString& destDir);

    /**
     * @brief Check whether a single archive entry path is safe (no absolute paths or '..').
     */
    static bool isSafeArchiveEntryPath(const QString& entryPath);

    /**
     * @brief Locate 7z.exe on PATH or standard install directories if available.
     */
    static QString findSevenZipExecutable();
};

} // namespace vkiz
