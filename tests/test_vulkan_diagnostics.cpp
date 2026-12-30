#include "core/ReleaseManager.h"
#include "core/VulkanDiagnostics.h"

#include <QtTest/QtTest>

namespace {

uint32_t encodeNvidiaDriver(uint32_t major, uint32_t minor, uint32_t secondary) {
    return (major << 22) | (minor << 14) | (secondary << 6);
}

vkiz::VulkanReport makeNvidiaReport(uint32_t driverMajor, uint32_t driverMinor,
                                    bool hasLoadStoreOpNone, bool hasRobustness2 = true) {
    vkiz::VulkanReport report;
    report.loaderFound = true;
    report.instanceApiVersion = QStringLiteral("1.3.280");

    vkiz::VulkanGpuInfo gpu;
    gpu.name = QStringLiteral("NVIDIA GeForce RTX 3060");
    gpu.vendorId = 0x10DE;
    gpu.vendorName = QStringLiteral("NVIDIA");
    gpu.deviceType = QStringLiteral("Discrete");
    gpu.apiMajor = 1;
    gpu.apiMinor = 3;
    gpu.apiPatch = 242;
    gpu.apiVersionString = QStringLiteral("1.3.242");
    gpu.driverMajor = driverMajor;
    gpu.driverMinor = driverMinor;
    gpu.driverPatch = 0;
    gpu.driverVersionString = QStringLiteral("%1.%2.0").arg(driverMajor).arg(driverMinor);
    gpu.hasLoadStoreOpNone = hasLoadStoreOpNone;
    gpu.hasMaintenance5 = hasLoadStoreOpNone;
    gpu.hasRobustness2 = hasRobustness2;
    if (hasLoadStoreOpNone) {
        gpu.extensions.insert(QStringLiteral("VK_KHR_load_store_op_none"));
        gpu.extensions.insert(QStringLiteral("VK_KHR_maintenance5"));
    }
    if (hasRobustness2) {
        gpu.extensions.insert(QStringLiteral("VK_EXT_robustness2"));
    }
    report.gpus.append(gpu);
    return report;
}

} // namespace

class TestVulkanDiagnostics : public QObject {
    Q_OBJECT

private slots:
    void decodesVendorDriverVersions() {
        uint32_t maj = 0, min = 0, pat = 0;
        const QString nv531 = vkiz::VulkanDiagnostics::decodeDriverVersion(
            0x10DE, encodeNvidiaDriver(531, 79, 0), &maj, &min, &pat);
        QCOMPARE(nv531, QStringLiteral("531.79.0"));
        QCOMPARE(maj, 531u);
        QCOMPARE(min, 79u);
        QCOMPARE(pat, 0u);

        const QString nv575 = vkiz::VulkanDiagnostics::decodeDriverVersion(
            0x10DE, encodeNvidiaDriver(575, 51, 2), &maj, &min, &pat);
        QCOMPARE(nv575, QStringLiteral("575.51.2"));

        // Intel Windows encoding: (major << 14) | minor
        const uint32_t intelRaw = (101u << 14) | 5590u;
        const QString intelStr = vkiz::VulkanDiagnostics::decodeDriverVersion(
            0x8086, intelRaw, &maj, &min, &pat);
#ifdef Q_OS_WIN
        QCOMPARE(intelStr, QStringLiteral("101.5590"));
#else
        QVERIFY(!intelStr.isEmpty());
#endif

        // AMD standard Vulkan encoding
        const uint32_t amdRaw = (2u << 22) | (0u << 12) | 300u;
        QCOMPARE(vkiz::VulkanDiagnostics::decodeDriverVersion(0x1002, amdRaw, &maj, &min, &pat),
                 QStringLiteral("2.0.300"));
    }

    void parsesMajorVersionTags() {
        QCOMPARE(vkiz::VulkanDiagnostics::parseMajorVersion(QStringLiteral("v3.2.1")), 3);
        QCOMPARE(vkiz::VulkanDiagnostics::parseMajorVersion(QStringLiteral("3.2")), 3);
        QCOMPARE(vkiz::VulkanDiagnostics::parseMajorVersion(QStringLiteral("v2.4.1-1")), 2);
        QCOMPARE(vkiz::VulkanDiagnostics::parseMajorVersion(QStringLiteral("2.13")), 2);
        QCOMPARE(vkiz::VulkanDiagnostics::parseMajorVersion(QStringLiteral("unknown")), 0);
    }

    void flagsOldNvidiaDriverForDxvk3AndVkd3d3() {
        const auto oldReport = makeNvidiaReport(531, 79, false);

        const auto dxvk3 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            oldReport, vkiz::LayerType::Dxvk, QStringLiteral("v3.2.1"));
        QVERIFY(!dxvk3.compatible);
        QCOMPARE(dxvk3.severity, QStringLiteral("warning"));
        QVERIFY(!dxvk3.recommendations.isEmpty());

        const auto vkd3d3 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            oldReport, vkiz::LayerType::Vkd3dProton, QStringLiteral("v3.2"),
            QStringLiteral("v3.2.1"));
        QVERIFY(!vkd3d3.compatible);
        QCOMPARE(vkd3d3.severity, QStringLiteral("warning"));
        QVERIFY(vkd3d3.warnings.size() >= 2);

        const auto dxvk2 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            oldReport, vkiz::LayerType::Dxvk, QStringLiteral("v2.4.1"));
        QVERIFY(dxvk2.compatible);
        QCOMPARE(dxvk2.severity, QStringLiteral("ok"));

        const auto vkd3d2 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            oldReport, vkiz::LayerType::Vkd3dProton, QStringLiteral("v2.13"),
            QStringLiteral("v2.4.1"));
        QVERIFY(vkd3d2.compatible);
        QCOMPARE(vkd3d2.severity, QStringLiteral("ok"));

        // Mesa3D 25+/26+ Zink warns on outdated driver; older Mesa3D 24.0.x passes
        const auto zink26 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            oldReport, vkiz::LayerType::Zink, QStringLiteral("26.3.2"));
        QVERIFY(!zink26.compatible);
        QCOMPARE(zink26.severity, QStringLiteral("warning"));
        QVERIFY(zink26.recommendations.join(QLatin1Char(' '))
                    .contains(QStringLiteral("23.x / 24.0.x")));

        const auto zink24 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            oldReport, vkiz::LayerType::Zink, QStringLiteral("24.0.9"));
        QVERIFY(zink24.compatible);
        QCOMPARE(zink24.severity, QStringLiteral("ok"));
    }

    void passesModernDriverWithRequiredExtensions() {
        const auto modern = makeNvidiaReport(595, 0, true);
        const auto dxvk3 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            modern, vkiz::LayerType::Dxvk, QStringLiteral("v3.2.1"));
        QVERIFY(dxvk3.compatible);
        QCOMPARE(dxvk3.severity, QStringLiteral("ok"));

        const auto vkd3d3 = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            modern, vkiz::LayerType::Vkd3dProton, QStringLiteral("v3.2"),
            QStringLiteral("v3.2.1"));
        QVERIFY(vkd3d3.compatible);
        QCOMPARE(vkd3d3.severity, QStringLiteral("ok"));

        const auto zink26Modern = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            modern, vkiz::LayerType::Zink, QStringLiteral("26.3.2"));
        QVERIFY(zink26Modern.compatible);
        QCOMPARE(zink26Modern.severity, QStringLiteral("ok"));
    }

    void evaluatesAmdIntelArcAndIntelIgpu() {
        auto makeGpuReport = [](uint32_t vendorId, const QString& name, const QString& devType,
                                uint32_t apiMaj, uint32_t apiMin, uint32_t dMaj, uint32_t dMin,
                                uint32_t dPat, bool modernExts) {
            vkiz::VulkanReport r;
            r.loaderFound = true;
            r.instanceApiVersion = QStringLiteral("%1.%2.0").arg(apiMaj).arg(apiMin);
            vkiz::VulkanGpuInfo g;
            g.name = name;
            g.vendorId = vendorId;
            g.deviceType = devType;
            g.apiMajor = apiMaj;
            g.apiMinor = apiMin;
            g.apiVersionString = QStringLiteral("%1.%2.0").arg(apiMaj).arg(apiMin);
            g.driverMajor = dMaj;
            g.driverMinor = dMin;
            g.driverPatch = dPat;
            g.driverVersionString = QStringLiteral("%1.%2.%3").arg(dMaj).arg(dMin).arg(dPat);
            g.hasLoadStoreOpNone = modernExts;
            g.hasMaintenance5 = modernExts;
            g.hasRobustness2 = modernExts;
            r.gpus.append(g);
            return r;
        };

        // AMD modern passes 3.x; outdated PAL/missing exts warns
        const auto amdModern =
            makeGpuReport(0x1002, QStringLiteral("AMD Radeon RX 7800 XT"),
                          QStringLiteral("Discrete"), 1, 3, 2, 0, 310, true);
        QVERIFY(vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
                    amdModern, vkiz::LayerType::Dxvk, QStringLiteral("v3.2.1"))
                    .compatible);

        const auto amdOld =
            makeGpuReport(0x1002, QStringLiteral("AMD Radeon RX 580"),
                          QStringLiteral("Discrete"), 1, 3, 2, 0, 220, false);
        const auto amdWarn = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            amdOld, vkiz::LayerType::Dxvk, QStringLiteral("v3.2.1"));
        QVERIFY(!amdWarn.compatible);
        QVERIFY(amdWarn.recommendations.join(QLatin1Char(' '))
                    .contains(QStringLiteral("Adrenalin")));

        // Intel Arc modern passes 3.x; old driver warns
        const auto arcModern =
            makeGpuReport(0x8086, QStringLiteral("Intel(R) Arc(TM) A770 Graphics"),
                          QStringLiteral("Discrete"), 1, 4, 101, 6737, 0, true);
        QVERIFY(vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
                    arcModern, vkiz::LayerType::Dxvk, QStringLiteral("v3.2.1"))
                    .compatible);

        const auto arcOld =
            makeGpuReport(0x8086, QStringLiteral("Intel(R) Arc(TM) A750 Graphics"),
                          QStringLiteral("Discrete"), 1, 3, 101, 5000, 0, true);
        const auto arcWarn = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            arcOld, vkiz::LayerType::Dxvk, QStringLiteral("v3.2.1"));
        QVERIFY(!arcWarn.compatible);
        QVERIFY(arcWarn.recommendations.join(QLatin1Char(' '))
                    .contains(QStringLiteral("Intel Arc")));

        // Intel iGPU legacy Vulkan 1.2 recommends DXVK-Sarek, and DXVK-Sarek passes preflight
        const auto uhdLegacy =
            makeGpuReport(0x8086, QStringLiteral("Intel(R) UHD Graphics 630"),
                          QStringLiteral("Integrated"), 1, 2, 100, 9999, 0, false);
        const auto uhdRes = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            uhdLegacy, vkiz::LayerType::Dxvk, QStringLiteral("v2.4.1"));
        QVERIFY(!uhdRes.compatible);
        QVERIFY(uhdRes.recommendations.join(QLatin1Char(' '))
                    .contains(QStringLiteral("DXVK-Sarek")));

        const auto sarekRes = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            uhdLegacy, vkiz::LayerType::DxvkSarek, QStringLiteral("v1.15.0"));
        QVERIFY(sarekRes.compatible);
        QCOMPARE(sarekRes.severity, QStringLiteral("ok"));

        // Intel Iris Xe on VKD3D-Proton 3.x warns about non-Arc iGPU limitations
        const auto irisXe =
            makeGpuReport(0x8086, QStringLiteral("Intel(R) Iris(R) Xe Graphics"),
                          QStringLiteral("Integrated"), 1, 3, 101, 6100, 0, true);
        const auto irisRes = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            irisXe, vkiz::LayerType::Vkd3dProton, QStringLiteral("v3.2"),
            QStringLiteral("v3.2.1"));
        QVERIFY(!irisRes.compatible);
        QVERIFY(irisRes.warnings.join(QLatin1Char(' '))
                    .contains(QStringLiteral("Non-Arc Intel iGPU")));
    }

    void parsesDxvkSarekReleasesAndSelectsCompatibleUpdates() {
        const QByteArray sarekJson = QByteArrayLiteral(
            "[{\"tag_name\":\"v1.15.0\",\"draft\":false,\"prerelease\":false,"
            "\"html_url\":\"https://github.com/pythonlover02/DXVK-Sarek/releases/tag/v1.15.0\","
            "\"published_at\":\"2026-10-01T12:00:00Z\","
            "\"assets\":[{\"name\":\"dxvk-sarek-1.15.0.tar.gz\","
            "\"browser_download_url\":\"https://example.com/dxvk-sarek-1.15.0.tar.gz\","
            "\"size\":5242880}]}]");
        const auto sarekRels =
            vkiz::ReleaseManager::parseReleasesJson(vkiz::LayerType::DxvkSarek, sarekJson);
        QCOMPARE(sarekRels.size(), 1);
        QCOMPARE(sarekRels.first().version, QStringLiteral("v1.15.0"));
        QCOMPARE(sarekRels.first().primaryAsset.name, QStringLiteral("dxvk-sarek-1.15.0.tar.gz"));

        // On an older NVIDIA 531.79 driver (lacks VK_KHR_load_store_op_none), best compatible
        // update from v2.3.1 must skip incompatible v3.2.1 and pick v2.4.1!
        const auto oldReport = makeNvidiaReport(531, 79, false);
        QVector<vkiz::ReleaseInfo> dxvkReleases;
        for (const QString& ver :
             {QStringLiteral("v3.2.1"), QStringLiteral("v2.4.1"), QStringLiteral("v2.3.1")}) {
            vkiz::ReleaseInfo r;
            r.layer = vkiz::LayerType::Dxvk;
            r.version = ver;
            r.tagName = ver;
            dxvkReleases.append(r);
        }

        const vkiz::ReleaseInfo* bestOld = vkiz::ReleaseManager::findBestCompatibleUpdate(
            dxvkReleases, QStringLiteral("v2.3.1"), vkiz::LayerType::Dxvk, oldReport);
        QVERIFY(bestOld != nullptr);
        QCOMPARE(bestOld->version, QStringLiteral("v2.4.1"));

        // On a modern NVIDIA 575+ driver, v3.2.1 IS selected
        const auto modernReport = makeNvidiaReport(575, 51, true);
        const vkiz::ReleaseInfo* bestModern = vkiz::ReleaseManager::findBestCompatibleUpdate(
            dxvkReleases, QStringLiteral("v2.3.1"), vkiz::LayerType::Dxvk, modernReport);
        QVERIFY(bestModern != nullptr);
        QCOMPARE(bestModern->version, QStringLiteral("v3.2.1"));
    }

    void handlesMissingLoader() {
        vkiz::VulkanReport empty;
        empty.loaderFound = false;
        const auto res = vkiz::VulkanDiagnostics::evaluateLayerCompatibility(
            empty, vkiz::LayerType::Dxvk, QStringLiteral("v2.4.1"));
        QVERIFY(!res.compatible);
        QCOMPARE(res.severity, QStringLiteral("error"));
    }

    void probesHostSystemSmokeTest() {
        const vkiz::VulkanReport report = vkiz::VulkanDiagnostics::probeSystem();
        qInfo() << "Vulkan loader found:" << report.loaderFound
                << "Instance API:" << report.instanceApiVersion
                << "GPUs:" << report.gpus.size();
        for (const vkiz::VulkanGpuInfo& gpu : report.gpus) {
            qInfo() << "  GPU:" << gpu.name << gpu.vendorName
                    << "API:" << gpu.apiVersionString
                    << "Driver:" << gpu.driverVersionString
                    << "loadStoreOpNone:" << gpu.hasLoadStoreOpNone
                    << "robustness2:" << gpu.hasRobustness2;
        }
        if (report.loaderFound) {
            QVERIFY(!report.instanceApiVersion.isEmpty());
        }
    }
};

QTEST_MAIN(TestVulkanDiagnostics)
#include "test_vulkan_diagnostics.moc"
