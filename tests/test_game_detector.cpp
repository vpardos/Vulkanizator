#include "core/AntiCheatDetector.h"
#include "core/CompatibilityDatabase.h"
#include "core/GameDetector.h"
#include "core/SettingsStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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

QByteArray makeMinimalPe64(const QStringList& dllNames) {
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
    if (!dllNames.isEmpty()) {
        writeU32(buf, optOff + 112 + 8, sectionRva);
        writeU32(buf, optOff + 112 + 12, static_cast<uint32_t>((dllNames.size() + 1) * 20));
    }

    writeU32(buf, sectionTableOff + 8, sectionSize);
    writeU32(buf, sectionTableOff + 12, sectionRva);
    writeU32(buf, sectionTableOff + 16, sectionSize);
    writeU32(buf, sectionTableOff + 20, sectionRawPtr);

    int nameCursor = (dllNames.size() + 1) * 20;
    for (int i = 0; i < dllNames.size(); ++i) {
        const QByteArray nameBytes = dllNames[i].toLatin1();
        const int descOff = sectionRawPtr + (i * 20);
        writeU32(buf, descOff + 12, sectionRva + static_cast<uint32_t>(nameCursor));
        writeU32(buf, descOff + 16, sectionRva + 0x3F0);
        buf.replace(sectionRawPtr + nameCursor, nameBytes.size(), nameBytes);
        buf[sectionRawPtr + nameCursor + nameBytes.size()] = '\0';
        nameCursor += nameBytes.size() + 1;
    }
    return buf;
}

void writeFileBytes(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(bytes), bytes.size());
}

} // namespace

class TestGameDetector : public QObject {
    Q_OBJECT

private slots:
    void prefersUnrealShippingBinaryOverRootBootstrapper() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        const QString gameDir = root.filePath(QStringLiteral("games/UnrealAdventure"));
        const QString rootStub = gameDir + QStringLiteral("/UnrealAdventure.exe");
        const QString shipping =
            gameDir + QStringLiteral("/UnrealAdventure/Binaries/Win64/UnrealAdventure-Win64-Shipping.exe");

        // Small root bootstrapper with no graphics imports vs UE Win64-Shipping binary
        writeFileBytes(rootStub, makeMinimalPe64({}));
        writeFileBytes(shipping, makeMinimalPe64({QStringLiteral("d3d12.dll"),
                                                  QStringLiteral("dxgi.dll")}));

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::AppSettings s = store.loadSettings();
        s.scanSteam = false;
        s.scanEpic = false;
        s.scanGog = false;
        s.scanUbisoft = false;
        s.scanEaApp = false;
        s.customScanDirs = {root.filePath(QStringLiteral("games"))};
        QVERIFY(store.saveSettings(s));

        vkiz::CompatibilityDatabase db;
        vkiz::AntiCheatDetector ac;
        vkiz::GameDetector detector(db, ac, store);

        const QVector<vkiz::GameEntry> games = detector.detectAll();
        QCOMPARE(games.size(), 1);
        QCOMPARE(QFileInfo(games.first().selectedExecutable).fileName(),
                 QStringLiteral("UnrealAdventure-Win64-Shipping.exe"));
        QVERIFY(games.first().currentExecutable()->detectedApis.contains(
            vkiz::GraphicsApi::DirectX12));

        // Remember user override of selected executable across rescans
        QVERIFY(store.setSelectedExecutableForGame(games.first().id, rootStub));
        const QVector<vkiz::GameEntry> rescanned = detector.detectAll();
        QCOMPARE(rescanned.size(), 1);
        QCOMPARE(QFileInfo(rescanned.first().selectedExecutable).fileName(),
                 QStringLiteral("UnrealAdventure.exe"));
    }

    void detectsGogUbisoftAndEaAppSourcesAndPersistsEnvVars() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        const QString gogDir = root.filePath(QStringLiteral("gog/Witcher3"));
        const QString ubiDir = root.filePath(QStringLiteral("ubi/WatchDogs"));
        const QString eaDir = root.filePath(QStringLiteral("ea/MassEffect"));
        writeFileBytes(gogDir + QStringLiteral("/bin/x64/witcher3.exe"),
                       makeMinimalPe64({QStringLiteral("d3d11.dll")}));
        writeFileBytes(ubiDir + QStringLiteral("/WatchDogs.exe"),
                       makeMinimalPe64({QStringLiteral("d3d11.dll")}));
        writeFileBytes(eaDir + QStringLiteral("/MassEffect.exe"),
                       makeMinimalPe64({QStringLiteral("d3d9.dll")}));

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::AppSettings s = store.loadSettings();
        s.scanSteam = false;
        s.scanEpic = false;
        s.scanGog = true;
        s.scanUbisoft = true;
        s.scanEaApp = true;
        QVERIFY(store.saveSettings(s));

        vkiz::CompatibilityDatabase db;
        vkiz::AntiCheatDetector ac;
        vkiz::GameDetector detector(db, ac, store);
        detector.setGogGamesOverride(
            {{QStringLiteral("gog:1207664643"), QStringLiteral("The Witcher 3"),
              vkiz::GameSource::Gog, gogDir, QStringLiteral("witcher3.exe")}});
        detector.setUbisoftGamesOverride(
            {{QStringLiteral("ubisoft:274"), QStringLiteral("WatchDogs"),
              vkiz::GameSource::Ubisoft, ubiDir, QString()}});
        detector.setEaGamesOverride(
            {{QStringLiteral("ea:me"), QStringLiteral("Mass Effect"),
              vkiz::GameSource::EaApp, eaDir, QString()}});

        const QVector<vkiz::GameEntry> games = detector.detectAll();
        QCOMPARE(games.size(), 3);

        QSet<int> sources;
        for (const vkiz::GameEntry& g : games) {
            sources.insert(static_cast<int>(g.source));
        }
        QVERIFY(sources.contains(static_cast<int>(vkiz::GameSource::Gog)));
        QVERIFY(sources.contains(static_cast<int>(vkiz::GameSource::Ubisoft)));
        QVERIFY(sources.contains(static_cast<int>(vkiz::GameSource::EaApp)));

        // Disabling GOG toggle omits GOG games on next scan
        s.scanGog = false;
        QVERIFY(store.saveSettings(s));
        QCOMPARE(detector.detectAll().size(), 2);

        // Per-game env var persistence round-trip
        QMap<QString, QString> env;
        env.insert(QStringLiteral("DXVK_HUD"), QStringLiteral("fps,api"));
        env.insert(QStringLiteral("DXVK_FILTER_DEVICE_NAME"), QStringLiteral("RTX 3060"));
        QVERIFY(store.setEnvVarsForGame(QStringLiteral("gog:1207664643"), env));
        const QMap<QString, QString> loaded = store.envVarsForGame(QStringLiteral("gog:1207664643"));
        QCOMPARE(loaded.value(QStringLiteral("DXVK_HUD")), QStringLiteral("fps,api"));
        QCOMPARE(loaded.value(QStringLiteral("DXVK_FILTER_DEVICE_NAME")),
                 QStringLiteral("RTX 3060"));
    }
};

QTEST_MAIN(TestGameDetector)
#include "test_game_detector.moc"
