#pragma once

/**
 * @file SteamVdfParser.h
 * @brief Minimal recursive-descent parser for Valve KeyValues (.vdf / .acf) files.
 */

#include <QMap>
#include <QString>
#include <QVariant>

namespace vkiz {

/**
 * @brief Represents a node in a Valve KeyValues (.vdf / .acf) document.
 *
 * Keys are stored lowercase for case-insensitive lookup while preserving order-independent access.
 */
struct VdfNode {
    bool isObject = false;
    QString value;
    QMap<QString, VdfNode> children;

    /** @brief Lookup a direct child key case-insensitively. Returns nullptr if missing. */
    const VdfNode* child(const QString& key) const;

    /** @brief Lookup a direct child string value case-insensitively. */
    QString stringValue(const QString& key, const QString& defaultValue = {}) const;
};

/**
 * @brief Parses Valve KeyValues files (e.g., libraryfolders.vdf, appmanifest_*.acf).
 */
class SteamVdfParser {
public:
    /**
     * @brief Parse VDF content from a UTF-8 string.
     * @param content Raw text contents of the VDF/ACF file.
     * @param root Output root object node containing top-level entries.
     * @param errorMessage Optional output error description on failure.
     * @return True if parsing succeeded without syntax errors.
     */
    static bool parse(const QString& content, VdfNode& root, QString* errorMessage = nullptr);

    /**
     * @brief Read and parse a VDF/ACF file from disk.
     * @param filePath Path to the .vdf or .acf file.
     * @param root Output root object node.
     * @param errorMessage Optional output error description on failure.
     * @return True if file was read and parsed successfully.
     */
    static bool parseFile(const QString& filePath, VdfNode& root, QString* errorMessage = nullptr);
};

} // namespace vkiz
