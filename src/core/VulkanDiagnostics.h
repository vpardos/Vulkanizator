#pragma once

/**
 * @file VulkanDiagnostics.h
 * @brief Runtime Vulkan GPU/driver probing and translation layer pre-flight checks.
 *
 * Dynamically loads vulkan-1.dll via QLibrary using minimal Khronos Vulkan C ABI
 * definitions (no link-time dependency on vulkan-1.lib and no <windows.h> include).
 */

#include "core/Types.h"

#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>

namespace vkiz {

/** @brief Hardware, API, driver, and extension snapshot for a single Vulkan physical device. */
struct VulkanGpuInfo {
    QString name;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    QString vendorName;
    QString gpuClass; ///< "NVIDIA", "AMD Radeon", "Intel Arc", "Intel iGPU", or "Other"
    QString deviceType;

    uint32_t apiMajor = 0;
    uint32_t apiMinor = 0;
    uint32_t apiPatch = 0;
    QString apiVersionString;

    uint32_t driverMajor = 0;
    uint32_t driverMinor = 0;
    uint32_t driverPatch = 0;
    QString driverVersionString;

    QSet<QString> extensions;

    bool hasLoadStoreOpNone = false;
    bool hasGraphicsPipelineLibrary = false;
    bool hasMaintenance5 = false;
    bool hasRobustness2 = false;
    bool hasDescriptorBuffer = false;
};

/** @brief Result of probing the host system's Vulkan loader and physical devices. */
struct VulkanReport {
    bool loaderFound = false;
    QString instanceApiVersion;
    QVector<VulkanGpuInfo> gpus;
    QString probeError;

    /**
     * @brief Return the primary GPU (prefers Discrete > Integrated > first reported).
     * @return Pointer to primary GPU info, or nullptr if no GPUs were enumerated.
     */
    const VulkanGpuInfo* primaryGpu() const;
};

/** @brief Outcome of evaluating a translation layer version against a VulkanReport. */
struct PreflightResult {
    bool compatible = true;
    QString severity = QStringLiteral("ok"); ///< "ok", "warning", or "error"
    QString headline;
    QStringList warnings;
    QStringList recommendations;
};

/** @brief Probes system Vulkan capabilities and checks layer/driver compatibility. */
class VulkanDiagnostics {
public:
    /**
     * @brief Probe the host system's Vulkan loader, GPUs, drivers, and extensions.
     *
     * Safe to invoke from a background thread. Always destroys the temporary VkInstance.
     */
    static VulkanReport probeSystem();

    /**
     * @brief Decode a vendor-specific Vulkan driverVersion integer into a human-readable string.
     * @param vendorId PCI vendor ID (e.g. 0x10DE NVIDIA, 0x8086 Intel, 0x1002 AMD).
     * @param rawVersion Raw VkPhysicalDeviceProperties::driverVersion value.
     */
    static QString decodeDriverVersion(uint32_t vendorId, uint32_t rawVersion,
                                       uint32_t* outMajor = nullptr,
                                       uint32_t* outMinor = nullptr,
                                       uint32_t* outPatch = nullptr);

    /**
     * @brief Extract the leading major version integer from a tag (e.g. "v3.2.1" -> 3).
     * @return Parsed major version, or 0 if no leading version number is present.
     */
    static int parseMajorVersion(const QString& versionTag);

    /**
     * @brief Evaluate whether the selected translation layer version is compatible with report.
     * @param report System Vulkan probe snapshot.
     * @param layer Translation layer backend.
     * @param layerVersion Version tag (e.g. "v3.2.1", "v2.4.1-1", "v3.2").
     * @param pairedDxvkVersion Paired DXVK version tag (used when layer == Vkd3dProton).
     */
    static PreflightResult evaluateLayerCompatibility(const VulkanReport& report,
                                                      LayerType layer,
                                                      const QString& layerVersion,
                                                      const QString& pairedDxvkVersion = {});
};

} // namespace vkiz
