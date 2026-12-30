#pragma once

/**
 * @file DxvkConfig.h
 * @brief Comment-preserving parser, editor, and atomic serializer for dxvk.conf files.
 */

#include <QMap>
#include <QString>
#include <QStringList>

namespace vkiz {

/**
 * @brief Parses, edits, and serializes DXVK configuration files (`dxvk.conf`).
 *
 * Preserves comments, blank lines, and unknown key-value entries when modifying known
 * options, and refuses to write into protected Windows system directories.
 */
class DxvkConfig {
public:
    /** @brief Parse `dxvk.conf` text into a DxvkConfig instance. */
    static DxvkConfig parse(const QString& content);

    /**
     * @brief Load a `dxvk.conf` file from disk.
     * @param filePath Absolute path to `dxvk.conf`.
     * @param ok Optional output flag set to true if the file was opened and read.
     * @return Parsed DxvkConfig (empty if file does not exist or cannot be read).
     */
    static DxvkConfig loadFromFile(const QString& filePath, bool* ok = nullptr);

    /**
     * @brief Atomically save this configuration to filePath using QSaveFile.
     * @param filePath Target `dxvk.conf` file path.
     * @param errorMessage Optional output error description on failure.
     * @return True on success, false on error or protected system directory.
     */
    bool saveToFile(const QString& filePath, QString* errorMessage = nullptr) const;

    /** @brief Return true if key is currently defined (uncommented). */
    bool hasKey(const QString& key) const;

    /** @brief Return the value for key, or defaultValue if absent. */
    QString value(const QString& key, const QString& defaultValue = {}) const;

    /**
     * @brief Set key to value (updates in place if present, appends otherwise).
     *
     * Passing an empty/whitespace-only value removes the key instead.
     */
    void setValue(const QString& key, const QString& value);

    /** @brief Remove all active assignments for key while preserving comments. */
    void removeKey(const QString& key);

    /** @brief Return a map of all active key -> value assignments. */
    QMap<QString, QString> allValues() const;

    /**
     * @brief Return all raw lines that are comments, blank lines, or keys NOT in knownKeys.
     * @param knownKeys Case-sensitive or case-insensitive set of keys managed by UI controls.
     */
    QString unknownAndCommentLines(const QStringList& knownKeys) const;

    /**
     * @brief Replace lines not belonging to knownKeys with customLines while preserving knownKeys.
     */
    void setUnknownAndCommentLines(const QStringList& knownKeys, const QString& customLines);

    /** @brief Serialize back to `dxvk.conf` text with a trailing newline. */
    QString serialize() const;

    /** @brief Split a `dxvk.hud` comma-separated value into normalized trimmed tokens. */
    static QStringList parseHudTokens(const QString& hudValue);

    /** @brief Join HUD tokens into a clean comma-separated `dxvk.hud` value. */
    static QString formatHudTokens(const QStringList& tokens);

private:
    struct Line {
        QString raw;
        bool isEntry = false;
        QString key;
        QString value;
    };

    static Line parseLine(const QString& rawLine);

    QList<Line> m_lines;
};

} // namespace vkiz
