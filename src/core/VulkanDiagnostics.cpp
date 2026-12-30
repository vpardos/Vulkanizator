#include "core/VulkanDiagnostics.h"

#include <QLibrary>
#include <QRegularExpression>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vkiz {
namespace {

#if defined(_WIN32) && !defined(_WIN64)
#define VKIZ_VKAPI_CALL __stdcall
#else
#define VKIZ_VKAPI_CALL
#endif

constexpr int32_t kVkSuccess = 0;
constexpr int32_t kVkStructureTypeApplicationInfo = 0;
constexpr int32_t kVkStructureTypeInstanceCreateInfo = 1;
constexpr uint32_t kVkApiVersion1_0 = (1u << 22);
constexpr uint32_t kVkApiVersion1_1 = (1u << 22) | (1u << 12);

constexpr uint32_t kVendorNvidia = 0x10DE;
constexpr uint32_t kVendorAmd = 0x1002;
constexpr uint32_t kVendorIntel = 0x8086;

using VkInstance = void*;
using VkPhysicalDevice = void*;
using PFN_vkVoidFunction = void(VKIZ_VKAPI_CALL*)();

struct VkApplicationInfoRaw {
    int32_t sType;
    const void* pNext;
    const char* pApplicationName;
    uint32_t applicationVersion;
    const char* pEngineName;
    uint32_t engineVersion;
    uint32_t apiVersion;
};

struct VkInstanceCreateInfoRaw {
    int32_t sType;
    const void* pNext;
    uint32_t flags;
    const VkApplicationInfoRaw* pApplicationInfo;
    uint32_t enabledLayerCount;
    const char* const* ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char* const* ppEnabledExtensionNames;
};

struct VkPhysicalDevicePropertiesRaw {
    uint32_t apiVersion;        // offset 0
    uint32_t driverVersion;     // offset 4
    uint32_t vendorID;          // offset 8
    uint32_t deviceID;          // offset 12
    uint32_t deviceType;        // offset 16
    char deviceName[256];       // offset 20..275
    uint8_t pipelineCacheUUID[16]; // offset 276..291
    uint8_t padding[1024];      // generous padding for limits & sparseProperties
};

struct VkExtensionPropertiesRaw {
    char extensionName[256];
    uint32_t specVersion;
};

using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction(VKIZ_VKAPI_CALL*)(VkInstance, const char*);
using PFN_vkEnumerateInstanceVersion = int32_t(VKIZ_VKAPI_CALL*)(uint32_t*);
using PFN_vkCreateInstance = int32_t(VKIZ_VKAPI_CALL*)(const VkInstanceCreateInfoRaw*, const void*,
                                                       VkInstance*);
using PFN_vkDestroyInstance = void(VKIZ_VKAPI_CALL*)(VkInstance, const void*);
using PFN_vkEnumeratePhysicalDevices = int32_t(VKIZ_VKAPI_CALL*)(VkInstance, uint32_t*,
                                                                 VkPhysicalDevice*);
using PFN_vkGetPhysicalDeviceProperties = void(VKIZ_VKAPI_CALL*)(VkPhysicalDevice,
                                                                 VkPhysicalDevicePropertiesRaw*);
using PFN_vkEnumerateDeviceExtensionProperties =
    int32_t(VKIZ_VKAPI_CALL*)(VkPhysicalDevice, const char*, uint32_t*, VkExtensionPropertiesRaw*);

QString formatApiVersion(uint32_t v, uint32_t* major = nullptr, uint32_t* minor = nullptr,
                         uint32_t* patch = nullptr) {
    const uint32_t maj = (v >> 22) & 0x7Fu;
    const uint32_t min = (v >> 12) & 0x3FFu;
    const uint32_t pat = v & 0xFFFu;
    if (major) *major = maj;
    if (minor) *minor = min;
    if (patch) *patch = pat;
    return QStringLiteral("%1.%2.%3").arg(maj).arg(min).arg(pat);
}

QString vendorNameFromId(uint32_t vendorId) {
    switch (vendorId) {
    case kVendorNvidia:
        return QStringLiteral("NVIDIA");
    case kVendorAmd:
        return QStringLiteral("AMD");
    case kVendorIntel:
        return QStringLiteral("Intel");
    default:
        return QStringLiteral("Other");
    }
}

QString deviceTypeName(uint32_t type) {
    switch (type) {
    case 1:
        return QStringLiteral("Integrated");
    case 2:
        return QStringLiteral("Discrete");
    case 3:
        return QStringLiteral("Virtual");
    case 4:
        return QStringLiteral("CPU");
    default:
        return QStringLiteral("Other");
    }
}

bool meetsApiVersion(const VulkanGpuInfo& gpu, uint32_t reqMajor, uint32_t reqMinor) {
    if (gpu.apiMajor != reqMajor) {
        return gpu.apiMajor > reqMajor;
    }
    return gpu.apiMinor >= reqMinor;
}

QString classifyGpu(const VulkanGpuInfo& gpu) {
    if (gpu.vendorId == kVendorNvidia) {
        return QStringLiteral("NVIDIA");
    }
    if (gpu.vendorId == kVendorAmd) {
        return QStringLiteral("AMD Radeon");
    }
    if (gpu.vendorId == kVendorIntel) {
        if (gpu.deviceType == QStringLiteral("Discrete") ||
            gpu.name.contains(QStringLiteral("Arc"), Qt::CaseInsensitive)) {
            return QStringLiteral("Intel Arc");
        }
        return QStringLiteral("Intel iGPU");
    }
    return QStringLiteral("Other");
}

QString vendorUpdateRecommendation(const VulkanGpuInfo& gpu, const QString& fallbackSuffix) {
    const QString cls = gpu.gpuClass.isEmpty() ? classifyGpu(gpu) : gpu.gpuClass;
    if (cls == QStringLiteral("NVIDIA")) {
        return QStringLiteral("Update your NVIDIA Game Ready driver (575+ recommended)%1.")
            .arg(fallbackSuffix);
    }
    if (cls == QStringLiteral("AMD Radeon")) {
        return QStringLiteral("Update to the latest AMD Software: Adrenalin Edition driver%1.")
            .arg(fallbackSuffix);
    }
    if (cls == QStringLiteral("Intel Arc")) {
        return QStringLiteral("Update to the latest Intel Arc Graphics Driver%1.")
            .arg(fallbackSuffix);
    }
    if (cls == QStringLiteral("Intel iGPU")) {
        return QStringLiteral("Update to the latest Intel Graphics Driver (Gen 11+/Iris Xe/Core Ultra)%1.")
            .arg(fallbackSuffix);
    }
    return QStringLiteral("Update your GPU graphics driver to the latest release%1.")
        .arg(fallbackSuffix);
}

bool isKnownOutdatedDriverForV3(const VulkanGpuInfo& gpu) {
    const QString cls = gpu.gpuClass.isEmpty() ? classifyGpu(gpu) : gpu.gpuClass;
    if (cls == QStringLiteral("NVIDIA")) {
        return gpu.driverMajor > 0 && gpu.driverMajor < 575;
    }
    if (cls == QStringLiteral("AMD Radeon")) {
        // AMD Windows Vulkan encodes internal PAL version (e.g. 2.0.xxx), not Adrenalin 24.x/25.x
        return gpu.driverMajor == 2 && gpu.driverMinor == 0 && gpu.driverPatch > 0 &&
               gpu.driverPatch < 270;
    }
    if (cls == QStringLiteral("Intel Arc") || cls == QStringLiteral("Intel iGPU")) {
        return gpu.driverMajor == 101 && gpu.driverMinor < 6000;
    }
    return false;
}

void evaluateDxvkRules(const VulkanGpuInfo& gpu, const QString& versionTag,
                       const QString& label, PreflightResult& result) {
    const QString cls = gpu.gpuClass.isEmpty() ? classifyGpu(gpu) : gpu.gpuClass;
    const int major = VulkanDiagnostics::parseMajorVersion(versionTag);
    if (major >= 3) {
        if (!meetsApiVersion(gpu, 1, 3)) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("%1 %2 requires Vulkan 1.3+, but %3 (%4) reports Vulkan %5.")
                    .arg(label, versionTag, gpu.name, cls, gpu.apiVersionString));
            result.recommendations.append(
                vendorUpdateRecommendation(
                    gpu, QStringLiteral(", or install DXVK-Sarek (Vulkan 1.1+) if your GPU lacks Vulkan 1.3")));
            return;
        }
        if (!gpu.hasLoadStoreOpNone) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("%1 %2 requires 'VK_KHR_load_store_op_none', which %3 (%4 %5) "
                               "does not report. Launching will fail with 'No adapters found'.")
                    .arg(label, versionTag, gpu.name, cls, gpu.driverVersionString));
            result.recommendations.append(vendorUpdateRecommendation(
                gpu, QStringLiteral(", or install DXVK v2.3.x / v2.4.x instead")));
        } else if (isKnownOutdatedDriverForV3(gpu)) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("%1 %2 recommends a newer %3 driver than %4.")
                    .arg(label, versionTag, cls, gpu.driverVersionString));
            result.recommendations.append(vendorUpdateRecommendation(
                gpu, QStringLiteral(", or install DXVK v2.3.x / v2.4.x instead")));
        }
        if (!gpu.hasMaintenance5) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("%1 %2 expects 'VK_KHR_maintenance5' (Vulkan 1.4 era), which %3 "
                               "(%4 %5) does not report.")
                    .arg(label, versionTag, gpu.name, cls, gpu.driverVersionString));
            result.recommendations.append(vendorUpdateRecommendation(
                gpu, QStringLiteral(", or install DXVK v2.3.x / v2.4.x instead")));
        }
    } else if (major == 2) {
        if (!meetsApiVersion(gpu, 1, 3)) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("%1 %2 requires Vulkan 1.3+, but %3 (%4) reports Vulkan %5.")
                    .arg(label, versionTag, gpu.name, cls, gpu.apiVersionString));
            result.recommendations.append(
                vendorUpdateRecommendation(
                    gpu, QStringLiteral(", or install DXVK-Sarek (Vulkan 1.1+) if your GPU lacks Vulkan 1.3")));
        }
    }
}

} // namespace

const VulkanGpuInfo* VulkanReport::primaryGpu() const {
    if (gpus.isEmpty()) {
        return nullptr;
    }
    for (const VulkanGpuInfo& g : gpus) {
        if (g.deviceType == QStringLiteral("Discrete")) {
            return &g;
        }
    }
    for (const VulkanGpuInfo& g : gpus) {
        if (g.deviceType == QStringLiteral("Integrated")) {
            return &g;
        }
    }
    return &gpus.first();
}

QString VulkanDiagnostics::decodeDriverVersion(uint32_t vendorId, uint32_t rawVersion,
                                               uint32_t* outMajor, uint32_t* outMinor,
                                               uint32_t* outPatch) {
    uint32_t maj = 0;
    uint32_t min = 0;
    uint32_t pat = 0;

    if (vendorId == kVendorNvidia) {
        maj = (rawVersion >> 22) & 0x3FFu;
        min = (rawVersion >> 14) & 0xFFu;
        pat = (rawVersion >> 6) & 0xFFu;
        if (outMajor) *outMajor = maj;
        if (outMinor) *outMinor = min;
        if (outPatch) *outPatch = pat;
        return QStringLiteral("%1.%2.%3").arg(maj).arg(min).arg(pat);
    }

#ifdef Q_OS_WIN
    if (vendorId == kVendorIntel) {
        maj = rawVersion >> 14;
        min = rawVersion & 0x3FFFu;
        if (outMajor) *outMajor = maj;
        if (outMinor) *outMinor = min;
        if (outPatch) *outPatch = 0;
        return QStringLiteral("%1.%2").arg(maj).arg(min);
    }
#endif

    maj = (rawVersion >> 22) & 0x3FFu;
    min = (rawVersion >> 12) & 0x3FFu;
    pat = rawVersion & 0xFFFu;
    if (outMajor) *outMajor = maj;
    if (outMinor) *outMinor = min;
    if (outPatch) *outPatch = pat;
    return QStringLiteral("%1.%2.%3").arg(maj).arg(min).arg(pat);
}

int VulkanDiagnostics::parseMajorVersion(const QString& versionTag) {
    static const QRegularExpression kRe(QStringLiteral("^[vV]?([0-9]+)"));
    const QRegularExpressionMatch match = kRe.match(versionTag.trimmed());
    if (!match.hasMatch()) {
        return 0;
    }
    bool ok = false;
    const int val = match.captured(1).toInt(&ok);
    return ok ? val : 0;
}

VulkanReport VulkanDiagnostics::probeSystem() {
    VulkanReport report;

    QLibrary lib(QStringLiteral("vulkan-1"));
    if (!lib.load()) {
        report.probeError = QStringLiteral("Vulkan runtime loader (vulkan-1.dll) could not be loaded: %1")
                                .arg(lib.errorString());
        return report;
    }
    report.loaderFound = true;

    const auto getProcAddr =
        reinterpret_cast<PFN_vkGetInstanceProcAddr>(lib.resolve("vkGetInstanceProcAddr"));
    if (!getProcAddr) {
        report.probeError = QStringLiteral("Could not resolve vkGetInstanceProcAddr.");
        return report;
    }

    const auto enumInstanceVersion = reinterpret_cast<PFN_vkEnumerateInstanceVersion>(
        getProcAddr(nullptr, "vkEnumerateInstanceVersion"));
    uint32_t instanceVersionRaw = kVkApiVersion1_0;
    if (enumInstanceVersion) {
        enumInstanceVersion(&instanceVersionRaw);
    }
    report.instanceApiVersion = formatApiVersion(instanceVersionRaw);

    const auto createInstance =
        reinterpret_cast<PFN_vkCreateInstance>(getProcAddr(nullptr, "vkCreateInstance"));
    if (!createInstance) {
        report.probeError = QStringLiteral("Could not resolve vkCreateInstance.");
        return report;
    }

    VkApplicationInfoRaw appInfo{};
    appInfo.sType = kVkStructureTypeApplicationInfo;
    appInfo.pApplicationName = "Vulkanizator";
    appInfo.applicationVersion = 1;
    appInfo.pEngineName = "Vulkanizator";
    appInfo.engineVersion = 1;
    appInfo.apiVersion = (instanceVersionRaw >= kVkApiVersion1_1) ? kVkApiVersion1_1 : kVkApiVersion1_0;

    VkInstanceCreateInfoRaw createInfo{};
    createInfo.sType = kVkStructureTypeInstanceCreateInfo;
    createInfo.pApplicationInfo = &appInfo;

    VkInstance instance = nullptr;
    const int32_t res = createInstance(&createInfo, nullptr, &instance);
    if (res != kVkSuccess || !instance) {
        report.probeError =
            QStringLiteral("vkCreateInstance failed (VkResult %1).").arg(res);
        return report;
    }

    const auto destroyInstance =
        reinterpret_cast<PFN_vkDestroyInstance>(getProcAddr(instance, "vkDestroyInstance"));
    const auto enumDevices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        getProcAddr(instance, "vkEnumeratePhysicalDevices"));
    const auto getProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        getProcAddr(instance, "vkGetPhysicalDeviceProperties"));
    const auto enumExts = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
        getProcAddr(instance, "vkEnumerateDeviceExtensionProperties"));

    if (enumDevices && getProps) {
        uint32_t deviceCount = 0;
        if (enumDevices(instance, &deviceCount, nullptr) == kVkSuccess && deviceCount > 0) {
            std::vector<VkPhysicalDevice> devices(deviceCount);
            if (enumDevices(instance, &deviceCount, devices.data()) == kVkSuccess) {
                for (VkPhysicalDevice dev : devices) {
                    VkPhysicalDevicePropertiesRaw props{};
                    std::memset(&props, 0, sizeof(props));
                    getProps(dev, &props);
                    props.deviceName[sizeof(props.deviceName) - 1] = '\0';

                    VulkanGpuInfo gpu;
                    gpu.name = QString::fromUtf8(props.deviceName);
                    gpu.vendorId = props.vendorID;
                    gpu.deviceId = props.deviceID;
                    gpu.vendorName = vendorNameFromId(props.vendorID);
                    gpu.deviceType = deviceTypeName(props.deviceType);
                    gpu.gpuClass = classifyGpu(gpu);
                    gpu.apiVersionString = formatApiVersion(props.apiVersion, &gpu.apiMajor,
                                                            &gpu.apiMinor, &gpu.apiPatch);
                    gpu.driverVersionString = decodeDriverVersion(
                        props.vendorID, props.driverVersion, &gpu.driverMajor, &gpu.driverMinor,
                        &gpu.driverPatch);

                    if (enumExts) {
                        uint32_t extCount = 0;
                        if (enumExts(dev, nullptr, &extCount, nullptr) == kVkSuccess &&
                            extCount > 0) {
                            std::vector<VkExtensionPropertiesRaw> exts(extCount);
                            if (enumExts(dev, nullptr, &extCount, exts.data()) == kVkSuccess) {
                                for (const VkExtensionPropertiesRaw& e : exts) {
                                    char safeName[256];
                                    std::memcpy(safeName, e.extensionName, sizeof(safeName));
                                    safeName[255] = '\0';
                                    gpu.extensions.insert(QString::fromLatin1(safeName));
                                }
                            }
                        }
                    }

                    gpu.hasLoadStoreOpNone =
                        gpu.extensions.contains(QStringLiteral("VK_KHR_load_store_op_none")) ||
                        meetsApiVersion(gpu, 1, 4);
                    gpu.hasGraphicsPipelineLibrary = gpu.extensions.contains(
                        QStringLiteral("VK_EXT_graphics_pipeline_library"));
                    gpu.hasMaintenance5 =
                        gpu.extensions.contains(QStringLiteral("VK_KHR_maintenance5")) ||
                        meetsApiVersion(gpu, 1, 4);
                    gpu.hasRobustness2 =
                        gpu.extensions.contains(QStringLiteral("VK_EXT_robustness2"));
                    gpu.hasDescriptorBuffer =
                        gpu.extensions.contains(QStringLiteral("VK_EXT_descriptor_buffer"));

                    report.gpus.append(std::move(gpu));
                }
            }
        }
    } else {
        report.probeError = QStringLiteral("Failed to resolve Vulkan device enumeration functions.");
    }

    if (destroyInstance) {
        destroyInstance(instance, nullptr);
    }

    return report;
}

PreflightResult VulkanDiagnostics::evaluateLayerCompatibility(const VulkanReport& report,
                                                              LayerType layer,
                                                              const QString& layerVersion,
                                                              const QString& pairedDxvkVersion) {
    PreflightResult result;

    if (!report.loaderFound) {
        result.compatible = false;
        result.severity = QStringLiteral("error");
        result.headline = QStringLiteral("Vulkan runtime (vulkan-1.dll) not found");
        result.warnings.append(report.probeError.isEmpty()
                                   ? QStringLiteral("No Vulkan loader detected on this system.")
                                   : report.probeError);
        result.recommendations.append(
            QStringLiteral("Install or update your GPU drivers (NVIDIA, AMD, or Intel) to provide "
                           "a Vulkan runtime."));
        return result;
    }

    const VulkanGpuInfo* gpu = report.primaryGpu();
    if (!gpu) {
        result.compatible = false;
        result.severity = QStringLiteral("error");
        result.headline = QStringLiteral("No Vulkan-capable GPU detected");
        result.warnings.append(
            QStringLiteral("Vulkan loader was found, but zero compatible GPUs were enumerated."));
        result.recommendations.append(
            QStringLiteral("Update your GPU drivers and verify Vulkan support."));
        return result;
    }

    const QString gpuClass = gpu->gpuClass.isEmpty() ? classifyGpu(*gpu) : gpu->gpuClass;

    if (layer == LayerType::Dxvk || layer == LayerType::DxvkGplAsync) {
        evaluateDxvkRules(*gpu, layerVersion, layerTypeToString(layer), result);
    } else if (layer == LayerType::DxvkSarek) {
        if (!meetsApiVersion(*gpu, 1, 1)) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("DXVK-Sarek %1 requires Vulkan 1.1+, but %2 (%3) reports Vulkan %4.")
                    .arg(layerVersion, gpu->name, gpuClass, gpu->apiVersionString));
            result.recommendations.append(vendorUpdateRecommendation(*gpu, {}));
        }
    } else if (layer == LayerType::Vkd3dProton) {
        if (!meetsApiVersion(*gpu, 1, 3)) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("VKD3D-Proton strictly requires Vulkan 1.3+, but %1 (%2) reports "
                               "Vulkan %3.")
                    .arg(gpu->name, gpuClass, gpu->apiVersionString));
            result.recommendations.append(vendorUpdateRecommendation(*gpu, {}));
        }
        if (!gpu->hasRobustness2) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("%1 (%2) does not report 'VK_EXT_robustness2', which VKD3D-Proton "
                               "uses.")
                    .arg(gpu->name, gpuClass));
        }

        // Also check the paired DXVK version supplying dxgi.dll
        if (!pairedDxvkVersion.isEmpty()) {
            evaluateDxvkRules(*gpu, pairedDxvkVersion, QStringLiteral("Paired DXVK"), result);
        }

        const int vkd3dMajor = parseMajorVersion(layerVersion);
        if (vkd3dMajor >= 3) {
            const bool outdated = isKnownOutdatedDriverForV3(*gpu);
            if (outdated || !gpu->hasLoadStoreOpNone || !gpu->hasMaintenance5) {
                result.compatible = false;
                result.severity = QStringLiteral("warning");
                result.warnings.append(
                    QStringLiteral("VKD3D-Proton %1 targets modern Vulkan 1.3/1.4 drivers; "
                                   "%2 (%3 %4) may crash or fail to initialize.")
                        .arg(layerVersion, gpu->name, gpuClass, gpu->driverVersionString));
                result.recommendations.append(vendorUpdateRecommendation(
                    *gpu,
                    QStringLiteral(", or pair VKD3D-Proton v2.11–v2.13 with DXVK v2.3.x / v2.4.x")));
            }
            if (gpuClass == QStringLiteral("Intel iGPU")) {
                result.compatible = false;
                result.severity = QStringLiteral("warning");
                result.warnings.append(
                    QStringLiteral("Non-Arc Intel iGPUs have limited descriptor/memory support "
                                   "under VKD3D-Proton 3.x on Windows."));
            }
        }
    } else if (layer == LayerType::Zink) {
        if (!meetsApiVersion(*gpu, 1, 1)) {
            result.compatible = false;
            result.severity = QStringLiteral("warning");
            result.warnings.append(
                QStringLiteral("Mesa3D Zink works best with Vulkan 1.1+, but %1 (%2) reports "
                               "Vulkan %3.")
                    .arg(gpu->name, gpuClass, gpu->apiVersionString));
            result.recommendations.append(vendorUpdateRecommendation(*gpu, {}));
        } else {
            const int mesaMajor = parseMajorVersion(layerVersion);
            if (mesaMajor >= 25 &&
                (!meetsApiVersion(*gpu, 1, 3) || isKnownOutdatedDriverForV3(*gpu) ||
                 !gpu->hasLoadStoreOpNone || !gpu->hasMaintenance5)) {
                result.compatible = false;
                result.severity = QStringLiteral("warning");
                result.warnings.append(
                    QStringLiteral("Mesa3D %1 Zink requires modern Vulkan 1.3/1.4 driver features "
                                   "and may fail OpenGL initialization (wglChoosePixelFormat "
                                   "returning 0) on %2 (%3 %4, Vulkan %5).")
                        .arg(layerVersion, gpu->name, gpuClass, gpu->driverVersionString,
                             gpu->apiVersionString));
                result.recommendations.append(vendorUpdateRecommendation(
                    *gpu, QStringLiteral(", or try an older Mesa3D 23.x / 24.0.x release instead")));
            }
        }
    }

    result.recommendations.removeDuplicates();

    if (result.compatible) {
        result.headline =
            QStringLiteral("GPU Ready: %1 (%2, Vulkan %3, driver %4)")
                .arg(gpu->name, gpuClass, gpu->apiVersionString, gpu->driverVersionString);
    } else {
        result.headline =
            QStringLiteral("Driver Compatibility Warning (%1, %2 %3, Vulkan %4)")
                .arg(gpu->name, gpuClass, gpu->driverVersionString, gpu->apiVersionString);
    }
    return result;
}

} // namespace vkiz
