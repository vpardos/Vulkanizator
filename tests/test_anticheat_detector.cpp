#include "core/AntiCheatDetector.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>

namespace {
void touchFile(const QString& path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write("stub"), 4);
}
} // namespace

class TestAntiCheatDetector : public QObject {
    Q_OBJECT

private slots:
    void detectsEasyAntiCheat() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        touchFile(dir.filePath(QStringLiteral("EasyAntiCheat/EasyAntiCheat_EOS.exe")));

        vkiz::AntiCheatDetector detector;
        QVERIFY(detector.loadSignatures(
            QStringLiteral(VULKANIZATOR_DATA_DIR "/anticheat_signatures.json")));
        const auto findings = detector.scanDirectory(dir.path());
        QVERIFY(!findings.isEmpty());
        QCOMPARE(findings.first().antiCheatName, QStringLiteral("Easy Anti-Cheat"));
    }

    void detectsBattlEyeAndVanguard() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        touchFile(dir.filePath(QStringLiteral("BattlEye/BEService_x64.exe")));
        touchFile(dir.filePath(QStringLiteral("vgc.exe")));

        vkiz::AntiCheatDetector detector;
        QVERIFY(detector.loadSignatures(
            QStringLiteral(VULKANIZATOR_DATA_DIR "/anticheat_signatures.json")));
        const auto findings = detector.scanDirectory(dir.path());
        QCOMPARE(findings.size(), 2);
    }

    void cleanGameDirectoryHasNoFindings() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        touchFile(dir.filePath(QStringLiteral("Game.exe")));
        touchFile(dir.filePath(QStringLiteral("data/textures.pak")));

        vkiz::AntiCheatDetector detector;
        QVERIFY(detector.loadSignatures(
            QStringLiteral(VULKANIZATOR_DATA_DIR "/anticheat_signatures.json")));
        QVERIFY(detector.scanDirectory(dir.path()).isEmpty());
    }
};

QTEST_MAIN(TestAntiCheatDetector)
#include "test_anticheat_detector.moc"
