#include "core/SteamVdfParser.h"

#include <QtTest/QtTest>

class TestSteamVdfParser : public QObject {
    Q_OBJECT

private slots:
    void parsesLibraryFoldersWithEscapedPaths() {
        const QString vdf = QStringLiteral(R"(
// Sample Steam libraryfolders.vdf
"libraryfolders"
{
    "0"
    {
        "path"  "C:\\Program Files (x86)\\Steam"
        "label" ""
    }
    "1"
    {
        "path"  "D:\\Games\\SteamLibrary"
        "apps"
        {
            "12210" "22000000000"
        }
    }
}
)");
        vkiz::VdfNode root;
        QString err;
        QVERIFY2(vkiz::SteamVdfParser::parse(vdf, root, &err), qPrintable(err));

        const vkiz::VdfNode* libs = root.child(QStringLiteral("libraryfolders"));
        QVERIFY(libs != nullptr);
        const vkiz::VdfNode* lib0 = libs->child(QStringLiteral("0"));
        QVERIFY(lib0 != nullptr);
        QCOMPARE(lib0->stringValue(QStringLiteral("path")),
                 QStringLiteral("C:\\Program Files (x86)\\Steam"));

        const vkiz::VdfNode* lib1 = libs->child(QStringLiteral("1"));
        QVERIFY(lib1 != nullptr);
        QCOMPARE(lib1->stringValue(QStringLiteral("path")),
                 QStringLiteral("D:\\Games\\SteamLibrary"));
        const vkiz::VdfNode* apps = lib1->child(QStringLiteral("apps"));
        QVERIFY(apps != nullptr);
        QCOMPARE(apps->stringValue(QStringLiteral("12210")), QStringLiteral("22000000000"));
    }

    void rejectsUnterminatedObject() {
        vkiz::VdfNode root;
        QString err;
        QVERIFY(!vkiz::SteamVdfParser::parse(QStringLiteral("\"AppState\" { \"appid\" \"10\""),
                                             root, &err));
        QVERIFY(!err.isEmpty());
    }

    void rejectsUnterminatedQuote() {
        vkiz::VdfNode root;
        QString err;
        QVERIFY(!vkiz::SteamVdfParser::parse(QStringLiteral("\"key\" \"unterminated"), root, &err));
        QVERIFY(!err.isEmpty());
    }

    void caseInsensitiveLookup() {
        vkiz::VdfNode root;
        QVERIFY(vkiz::SteamVdfParser::parse(
            QStringLiteral("\"AppState\" { \"InstallDir\" \"Portal 2\" }"), root));
        const vkiz::VdfNode* state = root.child(QStringLiteral("APPSTATE"));
        QVERIFY(state != nullptr);
        QCOMPARE(state->stringValue(QStringLiteral("installdir")), QStringLiteral("Portal 2"));
    }
};

QTEST_MAIN(TestSteamVdfParser)
#include "test_steam_vdf_parser.moc"
