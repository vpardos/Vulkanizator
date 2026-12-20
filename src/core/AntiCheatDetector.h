#pragma once

/**
 * @file AntiCheatDetector.h
 * @brief Local heuristic scanner for known anti-cheat files and directories.
 */

#include "core/Types.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace vkiz {

/** @brief A loaded heuristic signature rule from anticheat_signatures.json. */
struct AntiCheatSignature {
    QString name;
    QString severity;
    QStringList patterns;
    QString description;
};

/**
 * @brief Scans game installation folders against heuristic anti-cheat signatures.
 */
class AntiCheatDetector {
public:
    AntiCheatDetector() = default;

    /**
     * @brief Load signatures from a JSON file path (supports Qt resource paths like :/data/...).
     * @return True if signatures loaded successfully.
     */
    bool loadSignatures(const QString& jsonPath, QString* errorMessage = nullptr);

    /**
     * @brief Load default signatures from disk (<appDir>/data) or embedded Qt resources.
     * @return True if signatures loaded successfully.
     */
    bool loadDefaultSignatures();

    /** @brief Return the currently loaded signature rules. */
    const QVector<AntiCheatSignature>& signatures() const { return m_signatures; }

    /**
     * @brief Scan a game root directory for known anti-cheat artifacts.
     *
     * Performs a bounded-depth traversal and ignores symlinks/reparse points to avoid loops.
     * @param gameRootDir Directory to scan.
     * @param maxDepth Maximum subdirectory depth relative to gameRootDir (default: 3).
     * @return List of matched anti-cheat findings (deduplicated per anti-cheat name).
     */
    QVector<AntiCheatFinding> scanDirectory(const QString& gameRootDir, int maxDepth = 3) const;

private:
    QVector<AntiCheatSignature> m_signatures;
};

} // namespace vkiz
