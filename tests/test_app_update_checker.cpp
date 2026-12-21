#include "core/AppUpdateChecker.h"

#include <QSslSocket>
#include <QtTest/QtTest>

class TestAppUpdateChecker : public QObject {
    Q_OBJECT

private slots:
    void comparesSemanticVersions() {
        QCOMPARE(vkiz::AppUpdateChecker::compareVersions(QStringLiteral("0.1.0"),
                                                         QStringLiteral("v0.2.0")),
                 -1);
        QCOMPARE(vkiz::AppUpdateChecker::compareVersions(QStringLiteral("0.1.0"),
                                                         QStringLiteral("v0.1.0")),
                 0);
        QCOMPARE(vkiz::AppUpdateChecker::compareVersions(QStringLiteral("v1.0.0"),
                                                         QStringLiteral("0.9.9")),
                 1);
        QCOMPARE(vkiz::AppUpdateChecker::compareVersions(QStringLiteral("0.1.0-beta.1"),
                                                         QStringLiteral("0.1.0")),
                 -1);
        QCOMPARE(vkiz::AppUpdateChecker::compareVersions(QStringLiteral("0.1.0"),
                                                         QStringLiteral("0.1.0-rc1")),
                 1);
    }

    void parsesLatestReleaseJson() {
        const QByteArray payload = QByteArrayLiteral(R"({
            "tag_name": "v0.2.0",
            "name": "Vulkanizator v0.2.0",
            "body": "Bug fixes and improvements.",
            "html_url": "https://github.com/vpardos/Vulkanizator/releases/tag/v0.2.0",
            "published_at": "2026-12-25T12:00:00Z",
            "assets": [
                {
                    "name": "SHA256SUMS.txt",
                    "browser_download_url": "https://example.com/SHA256SUMS.txt"
                },
                {
                    "name": "Vulkanizator-v0.2.0-win64.zip",
                    "browser_download_url": "https://example.com/Vulkanizator-v0.2.0-win64.zip"
                }
            ]
        })");

        vkiz::AppUpdateInfo info;
        QString err;
        QVERIFY2(vkiz::AppUpdateChecker::parseLatestReleaseJson(payload, QStringLiteral("0.1.0"),
                                                                info, &err),
                 qPrintable(err));
        QVERIFY(info.updateAvailable);
        QCOMPARE(info.latestVersion, QStringLiteral("v0.2.0"));
        QCOMPARE(info.htmlUrl.toString(),
                 QStringLiteral("https://github.com/vpardos/Vulkanizator/releases/tag/v0.2.0"));
        QCOMPARE(info.assetDownloadUrl.toString(),
                 QStringLiteral("https://example.com/Vulkanizator-v0.2.0-win64.zip"));

        // Running same or newer version should NOT report updateAvailable
        QVERIFY(vkiz::AppUpdateChecker::parseLatestReleaseJson(payload, QStringLiteral("0.2.0"),
                                                               info));
        QVERIFY(!info.updateAvailable);
        QVERIFY(vkiz::AppUpdateChecker::parseLatestReleaseJson(payload, QStringLiteral("0.3.0"),
                                                               info));
        QVERIFY(!info.updateAvailable);
    }

    void parsesStandaloneExeAsset() {
        const QByteArray payload = QByteArrayLiteral(R"({
            "tag_name": "v0.2.0",
            "name": "Vulkanizator v0.2.0",
            "body": "Standalone binary release.",
            "html_url": "https://github.com/vpardos/Vulkanizator/releases/tag/v0.2.0",
            "published_at": "2026-12-25T12:00:00Z",
            "assets": [
                {
                    "name": "SHA256SUMS.txt",
                    "browser_download_url": "https://example.com/SHA256SUMS.txt"
                },
                {
                    "name": "Vulkanizator-v0.2.0-win64.exe",
                    "browser_download_url": "https://example.com/Vulkanizator-v0.2.0-win64.exe"
                }
            ]
        })");

        vkiz::AppUpdateInfo info;
        QString err;
        QVERIFY2(vkiz::AppUpdateChecker::parseLatestReleaseJson(payload, QStringLiteral("0.1.0"),
                                                                info, &err),
                 qPrintable(err));
        QVERIFY(info.updateAvailable);
        QCOMPARE(info.assetDownloadUrl.toString(),
                 QStringLiteral("https://example.com/Vulkanizator-v0.2.0-win64.exe"));
    }

#ifdef Q_OS_WIN
    void supportsHttpsTlsOnWindows() {
        QVERIFY2(QSslSocket::supportsSsl(),
                 "TLS/SSL backend must be available for HTTPS requests");
    }
#endif

    void rejectsInvalidJson() {
        vkiz::AppUpdateInfo info;
        QString err;
        QVERIFY(!vkiz::AppUpdateChecker::parseLatestReleaseJson(
            QByteArrayLiteral("{\"name\":\"missing tag\"}"), QStringLiteral("0.1.0"), info, &err));
        QVERIFY(!err.isEmpty());
    }
};

QTEST_MAIN(TestAppUpdateChecker)
#include "test_app_update_checker.moc"
