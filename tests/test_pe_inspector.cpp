#include "core/PeInspector.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <cstdint>

namespace {

void writeU16(QByteArray& buf, int offset, uint16_t val) {
    buf[offset] = static_cast<char>(val & 0xFF);
    buf[offset + 1] = static_cast<char>((val >> 8) & 0xFF);
}

void writeU32(QByteArray& buf, int offset, uint32_t val) {
    buf[offset] = static_cast<char>(val & 0xFF);
    buf[offset + 1] = static_cast<char>((val >> 8) & 0xFF);
    buf[offset + 2] = static_cast<char>((val >> 16) & 0xFF);
    buf[offset + 3] = static_cast<char>((val >> 24) & 0xFF);
}

/**
 * Builds a minimal valid PE32 (is64=false) or PE32+ (is64=true) executable importing dllNames.
 */
QByteArray makeSyntheticPe(bool is64, const QStringList& dllNames) {
    const int peOffset = 0x80;
    const int optSize = is64 ? 0xF0 : 0xE0;
    const int sectionTableOff = peOffset + 24 + optSize;
    const int sectionRawPtr = 0x200;
    const uint32_t sectionRva = 0x1000;
    const int sectionSize = 0x400;

    QByteArray buf(sectionRawPtr + sectionSize, '\0');

    // DOS header
    writeU16(buf, 0, 0x5A4D); // MZ
    writeU32(buf, 0x3C, peOffset);

    // PE signature + COFF header
    writeU32(buf, peOffset, 0x00004550); // PE\0\0
    writeU16(buf, peOffset + 4, is64 ? 0x8664 : 0x014C);
    writeU16(buf, peOffset + 6, 1); // NumberOfSections
    writeU16(buf, peOffset + 20, static_cast<uint16_t>(optSize));

    // Optional header
    const int optOff = peOffset + 24;
    writeU16(buf, optOff, is64 ? 0x020B : 0x010B);
    const int numDirsOff = optOff + (is64 ? 108 : 92);
    const int dataDirOff = optOff + (is64 ? 112 : 96);
    writeU32(buf, numDirsOff, 16);
    // Import directory (index 1)
    writeU32(buf, dataDirOff + 8, sectionRva);
    writeU32(buf, dataDirOff + 12, static_cast<uint32_t>((dllNames.size() + 1) * 20));

    // Single .rdata section
    writeU32(buf, sectionTableOff + 8, sectionSize);  // VirtualSize
    writeU32(buf, sectionTableOff + 12, sectionRva);  // VirtualAddress
    writeU32(buf, sectionTableOff + 16, sectionSize); // SizeOfRawData
    writeU32(buf, sectionTableOff + 20, sectionRawPtr);

    // Import descriptors + null-terminated ASCII DLL names
    int nameCursor = (dllNames.size() + 1) * 20;
    for (int i = 0; i < dllNames.size(); ++i) {
        const QByteArray nameBytes = dllNames[i].toLatin1();
        const int descOff = sectionRawPtr + (i * 20);
        writeU32(buf, descOff + 12, sectionRva + static_cast<uint32_t>(nameCursor)); // Name RVA
        writeU32(buf, descOff + 16, sectionRva + 0x3F0); // Non-zero FirstThunk
        buf.replace(sectionRawPtr + nameCursor, nameBytes.size(), nameBytes);
        buf[sectionRawPtr + nameCursor + nameBytes.size()] = '\0';
        nameCursor += nameBytes.size() + 1;
    }

    return buf;
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    return f.write(bytes) == bytes.size();
}

} // namespace

class TestPeInspector : public QObject {
    Q_OBJECT

private slots:
    void detectsPe32Dx9() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString exe = dir.filePath(QStringLiteral("game32.exe"));
        QVERIFY(writeFile(exe, makeSyntheticPe(false, {QStringLiteral("d3d9.dll")})));

        const vkiz::ExecutableInfo info = vkiz::PeInspector::inspectExecutable(exe);
        QCOMPARE(info.architecture, vkiz::Architecture::X86);
        QVERIFY(info.detectedApis.contains(vkiz::GraphicsApi::DirectX9));
        QVERIFY(info.importedGraphicsDlls.contains(QStringLiteral("d3d9.dll")));
    }

    void detectsPe32PlusDx11AndDx12() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString exe = dir.filePath(QStringLiteral("game64.exe"));
        QVERIFY(writeFile(exe, makeSyntheticPe(true, {QStringLiteral("d3d11.dll"),
                                                      QStringLiteral("D3D12.DLL"),
                                                      QStringLiteral("dxgi.dll")})));

        const vkiz::ExecutableInfo info = vkiz::PeInspector::inspectExecutable(exe);
        QCOMPARE(info.architecture, vkiz::Architecture::X64);
        QVERIFY(info.detectedApis.contains(vkiz::GraphicsApi::DirectX11));
        QVERIFY(info.detectedApis.contains(vkiz::GraphicsApi::DirectX12));
    }

    void detectsOpenGl() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString exe = dir.filePath(QStringLiteral("glgame.exe"));
        QVERIFY(writeFile(exe, makeSyntheticPe(true, {QStringLiteral("opengl32.dll")})));

        const vkiz::ExecutableInfo info = vkiz::PeInspector::inspectExecutable(exe);
        QCOMPARE(info.architecture, vkiz::Architecture::X64);
        QVERIFY(info.detectedApis.contains(vkiz::GraphicsApi::OpenGL));
    }

    void handlesMalformedAndTruncatedFilesSafely() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString bad = dir.filePath(QStringLiteral("corrupt.exe"));
        QVERIFY(writeFile(bad, QByteArrayLiteral("MZ\x00\x00short")));

        QString err;
        const vkiz::ExecutableInfo info = vkiz::PeInspector::inspectExecutable(bad, &err);
        QCOMPARE(info.architecture, vkiz::Architecture::Unknown);
        QVERIFY(!err.isEmpty());
    }

    void detectsDelayLoadedGraphicsDlls() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        // Minimal PE32+ with ZERO standard imports and a Delay-Load Import Directory (index 13)
        const int peOffset = 0x80;
        const int optSize = 0xF0;
        const int sectionTableOff = peOffset + 24 + optSize;
        const int sectionRawPtr = 0x200;
        const uint32_t sectionRva = 0x1000;
        const int sectionSize = 0x400;

        QByteArray buf(sectionRawPtr + sectionSize, '\0');
        writeU16(buf, 0, 0x5A4D);
        writeU32(buf, 0x3C, peOffset);
        writeU32(buf, peOffset, 0x00004550);
        writeU16(buf, peOffset + 4, 0x8664);
        writeU16(buf, peOffset + 6, 1);
        writeU16(buf, peOffset + 20, static_cast<uint16_t>(optSize));

        const int optOff = peOffset + 24;
        writeU16(buf, optOff, 0x020B);
        writeU32(buf, optOff + 108, 16);
        const int dataDirOff = optOff + 112;
        // Delay-load import directory is index 13 (offset 13 * 8 = 104)
        writeU32(buf, dataDirOff + 104, sectionRva);
        writeU32(buf, dataDirOff + 108, 64);

        writeU32(buf, sectionTableOff + 8, sectionSize);
        writeU32(buf, sectionTableOff + 12, sectionRva);
        writeU32(buf, sectionTableOff + 16, sectionSize);
        writeU32(buf, sectionTableOff + 20, sectionRawPtr);

        // ImgDelayDescr[0]: grAttrs = 1 (RVA), szName = sectionRva + 0x80
        writeU32(buf, sectionRawPtr + 0, 1);
        writeU32(buf, sectionRawPtr + 4, sectionRva + 0x80);
        const QByteArray dll = QByteArrayLiteral("d3d12.dll");
        buf.replace(sectionRawPtr + 0x80, dll.size(), dll);
        buf[sectionRawPtr + 0x80 + dll.size()] = '\0';

        const QString exe = dir.filePath(QStringLiteral("ue5_delayload.exe"));
        QVERIFY(writeFile(exe, buf));

        const vkiz::ExecutableInfo info = vkiz::PeInspector::inspectExecutable(exe);
        QCOMPARE(info.architecture, vkiz::Architecture::X64);
        QVERIFY(info.detectedApis.contains(vkiz::GraphicsApi::DirectX12));
        QVERIFY(info.importedGraphicsDlls.contains(QStringLiteral("d3d12.dll")));
    }
};

QTEST_MAIN(TestPeInspector)
#include "test_pe_inspector.moc"
