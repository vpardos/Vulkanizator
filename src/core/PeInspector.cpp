#include "core/PeInspector.h"

#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace vkiz {
namespace {

constexpr uint16_t kDosMagic = 0x5A4D; // "MZ"
constexpr uint32_t kPeSignature = 0x00004550; // "PE\0\0"
constexpr uint16_t kMachineI386 = 0x014C;
constexpr uint16_t kMachineAmd64 = 0x8664;
constexpr uint16_t kOptionalMagicPe32 = 0x010B;
constexpr uint16_t kOptionalMagicPe32Plus = 0x020B;
constexpr uint32_t kImportDirectoryIndex = 1;
constexpr uint32_t kDelayImportDirectoryIndex = 13;
constexpr uint32_t kMaxSections = 96;
constexpr uint32_t kMaxImportDescriptors = 512;
constexpr uint32_t kMaxDllNameLength = 256;

struct SectionHeader {
    uint32_t virtualSize = 0;
    uint32_t virtualAddress = 0;
    uint32_t rawDataSize = 0;
    uint32_t rawDataPtr = 0;
};

uint16_t readU16Le(const unsigned char* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readU32Le(const unsigned char* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t readU64Le(const unsigned char* p) {
    return static_cast<uint64_t>(readU32Le(p)) |
           (static_cast<uint64_t>(readU32Le(p + 4)) << 32);
}

bool readAt(QFile& file, qint64 offset, qint64 fileSize, unsigned char* dst, qint64 count) {
    if (offset < 0 || count < 0 || offset > fileSize || count > fileSize - offset) {
        return false;
    }
    if (!file.seek(offset)) {
        return false;
    }
    return file.read(reinterpret_cast<char*>(dst), count) == count;
}

bool rvaToFileOffset(uint32_t rva, const std::vector<SectionHeader>& sections, qint64& outOffset) {
    for (const SectionHeader& sec : sections) {
        const uint32_t span = sec.virtualSize > sec.rawDataSize ? sec.virtualSize : sec.rawDataSize;
        if (rva >= sec.virtualAddress && rva < sec.virtualAddress + span) {
            const uint32_t delta = rva - sec.virtualAddress;
            if (delta >= sec.rawDataSize) {
                return false;
            }
            outOffset = static_cast<qint64>(sec.rawDataPtr) + static_cast<qint64>(delta);
            return true;
        }
    }
    return false;
}

bool readNullTerminatedAscii(QFile& file, qint64 offset, qint64 fileSize, QString& out) {
    if (offset < 0 || offset >= fileSize) {
        return false;
    }
    if (!file.seek(offset)) {
        return false;
    }
    const qint64 toRead = std::min<qint64>(kMaxDllNameLength, fileSize - offset);
    const QByteArray bytes = file.read(toRead);
    const int nulIdx = bytes.indexOf('\0');
    if (nulIdx <= 0) {
        return false;
    }
    out = QString::fromLatin1(bytes.constData(), nulIdx);
    return true;
}

bool isGraphicsDll(const QString& lowerName) {
    static const QSet<QString> kKnown = {
        QStringLiteral("d3d8.dll"),
        QStringLiteral("d3d9.dll"),
        QStringLiteral("d3d10.dll"),
        QStringLiteral("d3d10_1.dll"),
        QStringLiteral("d3d10core.dll"),
        QStringLiteral("d3d11.dll"),
        QStringLiteral("d3d12.dll"),
        QStringLiteral("dxgi.dll"),
        QStringLiteral("opengl32.dll"),
        QStringLiteral("vulkan-1.dll"),
    };
    return kKnown.contains(lowerName);
}

} // namespace

QVector<GraphicsApi> PeInspector::classifyGraphicsApis(const QStringList& dllNames) {
    QVector<GraphicsApi> apis;
    auto addApi = [&apis](GraphicsApi api) {
        if (!apis.contains(api)) {
            apis.append(api);
        }
    };

    for (const QString& rawName : dllNames) {
        const QString name = rawName.trimmed().toLower();
        if (name == QStringLiteral("d3d8.dll")) {
            addApi(GraphicsApi::DirectX8);
        } else if (name == QStringLiteral("d3d9.dll")) {
            addApi(GraphicsApi::DirectX9);
        } else if (name == QStringLiteral("d3d10.dll") || name == QStringLiteral("d3d10_1.dll") ||
                   name == QStringLiteral("d3d10core.dll")) {
            addApi(GraphicsApi::DirectX10);
        } else if (name == QStringLiteral("d3d11.dll")) {
            addApi(GraphicsApi::DirectX11);
        } else if (name == QStringLiteral("d3d12.dll")) {
            addApi(GraphicsApi::DirectX12);
        } else if (name == QStringLiteral("opengl32.dll")) {
            addApi(GraphicsApi::OpenGL);
        } else if (name == QStringLiteral("vulkan-1.dll")) {
            addApi(GraphicsApi::Vulkan);
        }
    }
    return apis;
}

ExecutableInfo PeInspector::inspectExecutable(const QString& filePath, QString* errorMessage) {
    ExecutableInfo info;
    const QFileInfo fi(filePath);
    info.absolutePath = fi.absoluteFilePath();
    info.fileName = fi.fileName();
    info.fileSize = fi.size();

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Unable to open executable '%1': %2")
                                .arg(filePath, file.errorString());
        }
        return info;
    }

    const qint64 fileSize = file.size();
    info.fileSize = fileSize;

    // 1. DOS header (64 bytes minimum)
    unsigned char dosHeader[64]{};
    if (!readAt(file, 0, fileSize, dosHeader, sizeof(dosHeader))) {
        if (errorMessage) *errorMessage = QStringLiteral("File too small to be a PE executable");
        return info;
    }
    if (readU16Le(dosHeader) != kDosMagic) {
        if (errorMessage) *errorMessage = QStringLiteral("Missing MZ DOS signature");
        return info;
    }

    const uint32_t peOffset = readU32Le(dosHeader + 0x3C);

    // 2. PE signature (4 bytes) + COFF File Header (20 bytes)
    unsigned char ntHeader[24]{};
    if (!readAt(file, static_cast<qint64>(peOffset), fileSize, ntHeader, sizeof(ntHeader))) {
        if (errorMessage) *errorMessage = QStringLiteral("Invalid PE header offset");
        return info;
    }
    if (readU32Le(ntHeader) != kPeSignature) {
        if (errorMessage) *errorMessage = QStringLiteral("Missing PE signature");
        return info;
    }

    const uint16_t machine = readU16Le(ntHeader + 4);
    const uint16_t numSections = readU16Le(ntHeader + 6);
    const uint16_t optHeaderSize = readU16Le(ntHeader + 20);

    if (machine == kMachineAmd64) {
        info.architecture = Architecture::X64;
    } else if (machine == kMachineI386) {
        info.architecture = Architecture::X86;
    } else {
        info.architecture = Architecture::Unknown;
    }

    if (optHeaderSize < 2 || numSections == 0 || numSections > kMaxSections) {
        return info;
    }

    // 3. Optional header
    const qint64 optOffset = static_cast<qint64>(peOffset) + 24;
    if (optHeaderSize > 4096) {
        return info;
    }
    std::vector<unsigned char> optHeader(optHeaderSize);
    if (!readAt(file, optOffset, fileSize, optHeader.data(), optHeaderSize)) {
        return info;
    }

    const uint16_t optMagic = readU16Le(optHeader.data());
    uint32_t dataDirOffset = 0;
    uint32_t numDataDirs = 0;
    uint64_t imageBase = 0;

    if (optMagic == kOptionalMagicPe32 && optHeaderSize >= 96) {
        imageBase = readU32Le(optHeader.data() + 28);
        numDataDirs = readU32Le(optHeader.data() + 92);
        dataDirOffset = 96;
    } else if (optMagic == kOptionalMagicPe32Plus && optHeaderSize >= 112) {
        imageBase = readU64Le(optHeader.data() + 24);
        numDataDirs = readU32Le(optHeader.data() + 108);
        dataDirOffset = 112;
    } else {
        return info;
    }

    auto readDataDir = [&](uint32_t index, uint32_t& outRva, uint32_t& outSize) -> bool {
        if (numDataDirs <= index) {
            return false;
        }
        const uint32_t entryOff = dataDirOffset + (index * 8);
        if (entryOff + 8 > optHeaderSize) {
            return false;
        }
        outRva = readU32Le(optHeader.data() + entryOff);
        outSize = readU32Le(optHeader.data() + entryOff + 4);
        return outRva != 0 && outSize != 0;
    };

    uint32_t importRva = 0;
    uint32_t importSize = 0;
    const bool hasImports = readDataDir(kImportDirectoryIndex, importRva, importSize);

    uint32_t delayImportRva = 0;
    uint32_t delayImportSize = 0;
    const bool hasDelayImports =
        readDataDir(kDelayImportDirectoryIndex, delayImportRva, delayImportSize);

    if (!hasImports && !hasDelayImports) {
        return info;
    }

    // 4. Section headers (each is 40 bytes)
    const qint64 sectionTableOffset = optOffset + static_cast<qint64>(optHeaderSize);
    std::vector<SectionHeader> sections;
    sections.reserve(numSections);
    for (uint16_t i = 0; i < numSections; ++i) {
        unsigned char secBuf[40]{};
        if (!readAt(file, sectionTableOffset + static_cast<qint64>(i) * 40, fileSize, secBuf,
                    sizeof(secBuf))) {
            break;
        }
        SectionHeader sh;
        sh.virtualSize = readU32Le(secBuf + 8);
        sh.virtualAddress = readU32Le(secBuf + 12);
        sh.rawDataSize = readU32Le(secBuf + 16);
        sh.rawDataPtr = readU32Le(secBuf + 20);
        sections.push_back(sh);
    }

    QStringList detectedDlls;
    auto recordDllByRva = [&](uint32_t nameRva) {
        if (nameRva == 0) {
            return;
        }
        qint64 nameOffset = 0;
        if (!rvaToFileOffset(nameRva, sections, nameOffset)) {
            return;
        }
        QString dllName;
        if (readNullTerminatedAscii(file, nameOffset, fileSize, dllName)) {
            const QString lower = dllName.toLower();
            if (isGraphicsDll(lower) && !detectedDlls.contains(lower)) {
                detectedDlls.append(lower);
            }
        }
    };

    // 5. Walk Standard Import Descriptors (20 bytes each)
    qint64 importFileOffset = 0;
    if (hasImports && rvaToFileOffset(importRva, sections, importFileOffset)) {
        for (uint32_t i = 0; i < kMaxImportDescriptors; ++i) {
            unsigned char desc[20]{};
            if (!readAt(file, importFileOffset + static_cast<qint64>(i) * 20, fileSize, desc,
                        sizeof(desc))) {
                break;
            }
            const uint32_t origFirstThunk = readU32Le(desc);
            const uint32_t nameRva = readU32Le(desc + 12);
            const uint32_t firstThunk = readU32Le(desc + 16);

            if (origFirstThunk == 0 && nameRva == 0 && firstThunk == 0) {
                break; // Null terminator descriptor
            }
            recordDllByRva(nameRva);
        }
    }

    // 6. Walk Delay-Load Import Descriptors (32 bytes each, Data Directory index 13)
    qint64 delayFileOffset = 0;
    if (hasDelayImports && rvaToFileOffset(delayImportRva, sections, delayFileOffset)) {
        for (uint32_t i = 0; i < kMaxImportDescriptors; ++i) {
            unsigned char desc[32]{};
            if (!readAt(file, delayFileOffset + static_cast<qint64>(i) * 32, fileSize, desc,
                        sizeof(desc))) {
                break;
            }
            const uint32_t grAttrs = readU32Le(desc);
            const uint32_t rawName = readU32Le(desc + 4);
            const uint32_t pIAT = readU32Le(desc + 12);
            const uint32_t pINT = readU32Le(desc + 16);

            if (grAttrs == 0 && rawName == 0 && pIAT == 0 && pINT == 0) {
                break; // Null terminator descriptor
            }
            if (rawName == 0) {
                continue;
            }

            uint32_t nameRva = 0;
            if ((grAttrs & 1u) != 0) {
                // Modern RVA-based delay-load descriptor (dlattrRva == 1)
                nameRva = rawName;
            } else {
                // Legacy VA-based descriptor (PE32 only)
                const uint64_t va = static_cast<uint64_t>(rawName);
                if (va >= imageBase && (va - imageBase) <= 0xFFFFFFFFull) {
                    nameRva = static_cast<uint32_t>(va - imageBase);
                }
            }
            recordDllByRva(nameRva);
        }
    }

    info.importedGraphicsDlls = detectedDlls;
    info.detectedApis = classifyGraphicsApis(detectedDlls);
    return info;
}

} // namespace vkiz
