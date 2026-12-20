#include "core/LayerLogInspector.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>

namespace {

void writeTextFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(content), content.size());
}

vkiz::GameEntry makeGame(const QString& exePath) {
    vkiz::GameEntry g;
    g.id = QStringLiteral("test:loggame");
    g.title = QStringLiteral("F1 2020");
    g.installDir = QFileInfo(exePath).absolutePath();
    g.selectedExecutable = exePath;
    vkiz::ExecutableInfo ei;
    ei.absolutePath = exePath;
    ei.fileName = QFileInfo(exePath).fileName();
    g.executables.append(ei);
    return g;
}

} // namespace

class TestLogInspector : public QObject {
    Q_OBJECT

private slots:
    void findsParsesAndClearsLayerLogs() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        const QString exe = root.filePath(QStringLiteral("game/F1_2020_dx12.exe"));
        writeTextFile(exe, "exe");
        const QString dxgiLog = root.filePath(QStringLiteral("game/F1_2020_dx12_dxgi.log"));
        const QString zinkLog = root.filePath(QStringLiteral("game/zink_log.txt"));
        const QString unrelatedLog = root.filePath(QStringLiteral("game/launcher.log"));

        writeTextFile(dxgiLog,
                      "warn:  CreateDXGIFactory2: Ignoring flags\n"
                      "info:  Game: F1_2020_dx12.exe\n"
                      "info:  DXVK: 3.2.1\n"
                      "info:  Found device: NVIDIA GeForce RTX 3060 (NVIDIA 531.79.0)\n"
                      "info:    Skipping: Device does not support required feature "
                      "'khrLoadStoreOpNone' (extension: VK_KHR_load_store_op_none)\n"
                      "warn:  DXVK: No adapters found. Please check your device filter settings\n"
                      "err:   Failed to initialize DXVK.\n");
        writeTextFile(zinkLog, "MESA: warning: test\n");
        writeTextFile(unrelatedLog, "not a layer log\n");

        const vkiz::GameEntry game = makeGame(exe);
        const auto logs = vkiz::LayerLogInspector::findLogsForGame(game);
        QCOMPARE(logs.size(), 2);

        const auto analysis = vkiz::LayerLogInspector::inspectLogFile(dxgiLog);
        QVERIFY(!analysis.truncated);
        QVERIFY(analysis.errors.size() >= 2);
        QVERIFY(!analysis.warnings.isEmpty());
        QVERIFY(!analysis.diagnosticHints.isEmpty());
        QVERIFY(analysis.diagnosticHints.join(QLatin1Char(' '))
                    .contains(QStringLiteral("VK_KHR_load_store_op_none")));

        const auto clearRes = vkiz::LayerLogInspector::clearLogsForGame(game);
        QVERIFY(clearRes.success);
        QVERIFY(!QFileInfo::exists(dxgiLog));
        QVERIFY(!QFileInfo::exists(zinkLog));
        QVERIFY(QFileInfo::exists(unrelatedLog));
    }

    void truncatesLargeLogsSafely() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString logPath = root.filePath(QStringLiteral("big_dxgi.log"));
        QByteArray data(4096, 'A');
        data.append("\nerr:   Failed to initialize DXVK.\n");
        writeTextFile(logPath, data);

        const auto analysis = vkiz::LayerLogInspector::inspectLogFile(logPath, 512);
        QVERIFY(analysis.truncated);
        QVERIFY(!analysis.errors.isEmpty());
    }
};

QTEST_MAIN(TestLogInspector)
#include "test_log_inspector.moc"
