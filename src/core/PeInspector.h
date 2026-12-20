#pragma once

/**
 * @file PeInspector.h
 * @brief Bounds-checked PE32/PE32+ header and import table inspector.
 *
 * Uses QFile seeks and fixed-width integers (no <windows.h>) to inspect executable
 * architecture and imported graphics DLLs without loading entire executables into memory.
 */

#include "core/Types.h"

#include <QString>

namespace vkiz {

/** @brief Inspects Windows PE executables (.exe / .dll) for architecture and graphics APIs. */
class PeInspector {
public:
    /**
     * @brief Inspect a PE executable file and populate ExecutableInfo.
     * @param filePath Absolute path to the executable file.
     * @param errorMessage Optional output error string when inspection fails.
     * @return Populated ExecutableInfo; architecture is Unknown on invalid/non-PE files.
     */
    static ExecutableInfo inspectExecutable(const QString& filePath,
                                            QString* errorMessage = nullptr);

    /**
     * @brief Classify a list of imported DLL names into GraphicsApi values.
     * @param dllNames DLL filenames (case-insensitive).
     * @return Deduplicated list of detected GraphicsApi values.
     */
    static QVector<GraphicsApi> classifyGraphicsApis(const QStringList& dllNames);
};

} // namespace vkiz
