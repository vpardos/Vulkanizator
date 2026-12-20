#pragma once

/**
 * @file LayerLogInspector.h
 * @brief Discovers, parses, and cleans DXVK, VKD3D-Proton, and Zink log files for a game.
 */

#include "core/Types.h"

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace vkiz {

/** @brief Metadata for a discovered translation layer log file. */
struct LayerLogFile {
    QString absolutePath;
    QString fileName;
    QDateTime lastModified;
    qint64 sizeBytes = 0;
};

/** @brief Parsed diagnostics and tail preview of a single translation layer log file. */
struct LayerLogAnalysis {
    QString filePath;
    QString fileName;
    QStringList errors;
    QStringList warnings;
    QStringList diagnosticHints;
    QString tailContent;
    bool truncated = false;
};

/** @brief Finds, analyzes, and safely removes translation layer log files next to a game. */
class LayerLogInspector {
public:
    /**
     * @brief Discover DXVK, VKD3D-Proton, and Zink log files for game (newest first).
     */
    static QVector<LayerLogFile> findLogsForGame(const GameEntry& game);

    /**
     * @brief Read and analyze the tail of a log file, extracting errors and actionable hints.
     * @param filePath Path to the log file.
     * @param maxTailBytes Maximum trailing bytes to read (default: 128 KiB).
     */
    static LayerLogAnalysis inspectLogFile(const QString& filePath,
                                           qint64 maxTailBytes = 128 * 1024);

    /**
     * @brief Delete discovered translation layer logs for game (never touches protected dirs).
     */
    static OperationResult clearLogsForGame(const GameEntry& game);
};

} // namespace vkiz
