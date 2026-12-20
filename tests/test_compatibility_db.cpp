#include "core/CompatibilityDatabase.h"

#include <QtTest/QtTest>

class TestCompatibilityDb : public QObject {
    Q_OBJECT

private slots:
    void loadsCuratedDatabaseAndMatchesEntries() {
        vkiz::CompatibilityDatabase db;
        QString err;
        QVERIFY2(db.loadFromFile(QStringLiteral(VULKANIZATOR_DATA_DIR "/compatibility_db.json"),
                                 &err),
                 qPrintable(err));
        QVERIFY(db.entries().size() >= 25);

        // Steam AppID match: GTA IV
        const vkiz::CompatibilityEntry* gta = db.findBySteamAppId(QStringLiteral("12210"));
        QVERIFY(gta != nullptr);
        QCOMPARE(gta->status, vkiz::CompatibilityStatus::Verified);
        QVERIFY(gta->hasRecommendedLayer);
        QCOMPARE(gta->recommendedLayer, vkiz::LayerType::DxvkGplAsync);

        // Executable match: Valorant (anti-cheat blocked)
        const vkiz::CompatibilityEntry* val =
            db.findByExecutable(QStringLiteral("VALORANT-Win64-Shipping.exe"));
        QVERIFY(val != nullptr);
        QCOMPARE(val->status, vkiz::CompatibilityStatus::AntiCheatBlocked);
        QVERIFY(val->antiCheat.blocksTranslationLayers);

        // Full GameEntry match: Elden Ring
        vkiz::GameEntry er;
        er.title = QStringLiteral("Elden Ring");
        er.steamAppId = QStringLiteral("1245620");
        const vkiz::CompatibilityEntry* erEntry = db.matchGame(er);
        QVERIFY(erEntry != nullptr);
        QVERIFY(erEntry->antiCheat.blocksTranslationLayers);
        QVERIFY(erEntry->antiCheat.offlineBypassPossible);
    }

    void rejectsUnsupportedSchemaVersion() {
        vkiz::CompatibilityDatabase db;
        QString err;
        QVERIFY(!db.loadFromJsonBytes(
            QByteArrayLiteral("{\"schemaVersion\":99,\"games\":[]}"), &err));
        QVERIFY(!err.isEmpty());
    }
};

QTEST_MAIN(TestCompatibilityDb)
#include "test_compatibility_db.moc"
