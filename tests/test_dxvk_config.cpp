#include "core/DxvkConfig.h"

#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>

class TestDxvkConfig : public QObject {
    Q_OBJECT

private slots:
    void parsesEditsAndPreservesCommentsAndUnknownKeys() {
        const QString initial = QStringLiteral(
            "# User custom comment\n"
            "dxgi.customVendorId = 10de # inline comment\n"
            "dxvk.hud = fps, api\n"
            "dxvk.maxFrameRate = 60\n");

        vkiz::DxvkConfig cfg = vkiz::DxvkConfig::parse(initial);
        QCOMPARE(cfg.value(QStringLiteral("dxgi.customVendorId")), QStringLiteral("10de"));
        QCOMPARE(cfg.value(QStringLiteral("dxvk.hud")), QStringLiteral("fps, api"));
        QCOMPARE(cfg.value(QStringLiteral("dxvk.maxFrameRate")), QStringLiteral("60"));

        // Update existing key, remove one, add new key
        cfg.setValue(QStringLiteral("dxvk.maxFrameRate"), QStringLiteral("120"));
        cfg.setValue(QStringLiteral("dxvk.enableAsync"), QStringLiteral("True"));
        cfg.removeKey(QStringLiteral("dxvk.hud"));

        QVERIFY(!cfg.hasKey(QStringLiteral("dxvk.hud")));
        QCOMPARE(cfg.value(QStringLiteral("dxvk.maxFrameRate")), QStringLiteral("120"));
        QCOMPARE(cfg.value(QStringLiteral("dxvk.enableAsync")), QStringLiteral("True"));

        const QString out = cfg.serialize();
        QVERIFY(out.contains(QStringLiteral("# User custom comment")));
        QVERIFY(out.contains(QStringLiteral("dxgi.customVendorId = 10de")));
        QVERIFY(out.contains(QStringLiteral("dxvk.maxFrameRate = 120")));
        QVERIFY(out.contains(QStringLiteral("dxvk.enableAsync = True")));
        QVERIFY(!out.contains(QStringLiteral("dxvk.hud")));
    }

    void roundTripsThroughFileAndHudTokens() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QStringList tokens =
            vkiz::DxvkConfig::parseHudTokens(QStringLiteral("fps, api, FPS, devinfo , scale=1.25"));
        QCOMPARE(tokens.size(), 4);
        QCOMPARE(vkiz::DxvkConfig::formatHudTokens(tokens),
                 QStringLiteral("fps,api,devinfo,scale=1.25"));

        vkiz::DxvkConfig cfg;
        cfg.setValue(QStringLiteral("dxvk.hud"), vkiz::DxvkConfig::formatHudTokens(tokens));
        cfg.setValue(QStringLiteral("dxgi.syncInterval"), QStringLiteral("0"));

        const QString confPath = dir.filePath(QStringLiteral("dxvk.conf"));
        QString err;
        QVERIFY2(cfg.saveToFile(confPath, &err), qPrintable(err));
        QVERIFY(QFileInfo::exists(confPath));

        bool loaded = false;
        const vkiz::DxvkConfig reloaded = vkiz::DxvkConfig::loadFromFile(confPath, &loaded);
        QVERIFY(loaded);
        QCOMPARE(reloaded.value(QStringLiteral("dxvk.hud")),
                 QStringLiteral("fps,api,devinfo,scale=1.25"));
        QCOMPARE(reloaded.value(QStringLiteral("dxgi.syncInterval")), QStringLiteral("0"));
    }

    void refusesProtectedSystemDirectory() {
        vkiz::DxvkConfig cfg;
        cfg.setValue(QStringLiteral("dxvk.hud"), QStringLiteral("fps"));
        QString err;
        QVERIFY(!cfg.saveToFile(QStringLiteral("C:/Windows/System32/dxvk.conf"), &err));
        QVERIFY(!err.isEmpty());
    }
};

QTEST_MAIN(TestDxvkConfig)
#include "test_dxvk_config.moc"
