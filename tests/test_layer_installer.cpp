#include "core/LayerInstaller.h"
#include "core/SettingsStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>

namespace {

void writeBytes(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(content), content.size());
}

QByteArray readBytes(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

vkiz::GameEntry makeGame(const QString& exePath, vkiz::Architecture arch) {
    vkiz::GameEntry g;
    g.id = QStringLiteral("test:game");
    g.title = QStringLiteral("Test Game");
    g.installDir = QFileInfo(exePath).absolutePath();
    g.selectedExecutable = exePath;
    vkiz::ExecutableInfo ei;
    ei.absolutePath = exePath;
    ei.fileName = QFileInfo(exePath).fileName();
    ei.architecture = arch;
    g.executables.append(ei);
    return g;
}

} // namespace

class TestLayerInstaller : public QObject {
    Q_OBJECT

private slots:
    void dxvkInstallUpdateUninstallRestoresBackup() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::LayerInstaller installer(store);

        const QString gameExe = root.filePath(QStringLiteral("game/Game.exe"));
        writeBytes(gameExe, "exe");
        const QString origD3d9 = root.filePath(QStringLiteral("game/d3d9.dll"));
        writeBytes(origD3d9, "ORIGINAL_D3D9");

        // Cache v1 and v2 DXVK (x32 layout)
        const QString v1Cache = root.filePath(QStringLiteral("cache/dxvk/v1"));
        writeBytes(v1Cache + QStringLiteral("/dxvk-1.0/x32/d3d9.dll"), "DXVK_V1");
        const QString v2Cache = root.filePath(QStringLiteral("cache/dxvk/v2"));
        writeBytes(v2Cache + QStringLiteral("/dxvk-2.0/x32/d3d9.dll"), "DXVK_V2");

        vkiz::GameEntry game = makeGame(gameExe, vkiz::Architecture::X86);
        vkiz::InstallOptions opts;
        opts.layer = vkiz::LayerType::Dxvk;
        opts.version = QStringLiteral("v1");
        opts.layerCacheDir = v1Cache;
        opts.installD3d9 = true;
        opts.installD3d10And11 = false;
        opts.installDxgi = false;

        QVERIFY2(installer.install(game, opts).success, "Install v1 failed");
        QCOMPARE(readBytes(origD3d9), QByteArrayLiteral("DXVK_V1"));
        QCOMPARE(readBytes(origD3d9 + QLatin1String(vkiz::LayerInstaller::kBackupSuffix)),
                 QByteArrayLiteral("ORIGINAL_D3D9"));

        // Update to v2 — original backup must NOT be overwritten
        opts.version = QStringLiteral("v2");
        opts.layerCacheDir = v2Cache;
        QVERIFY2(installer.update(game, opts).success, "Update to v2 failed");
        QCOMPARE(readBytes(origD3d9), QByteArrayLiteral("DXVK_V2"));
        QCOMPARE(readBytes(origD3d9 + QLatin1String(vkiz::LayerInstaller::kBackupSuffix)),
                 QByteArrayLiteral("ORIGINAL_D3D9"));

        // Uninstall restores exact original DLL
        QVERIFY2(installer.uninstall(game).success, "Uninstall failed");
        QCOMPARE(readBytes(origD3d9), QByteArrayLiteral("ORIGINAL_D3D9"));
        QVERIFY(!QFileInfo::exists(origD3d9 + QLatin1String(vkiz::LayerInstaller::kBackupSuffix)));
    }

    void vkd3dProtonPairsDxvkDxgiAndUsesX86Dir() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::LayerInstaller installer(store);

        const QString gameExe = root.filePath(QStringLiteral("dx12game/Game.exe"));
        writeBytes(gameExe, "exe");

        // VKD3D-Proton uses x86/, while DXVK uses x32/
        const QString vkd3dCache = root.filePath(QStringLiteral("cache/vkd3d/2.13"));
        writeBytes(vkd3dCache + QStringLiteral("/vkd3d-proton-2.13/x86/d3d12.dll"), "VKD3D_12");
        writeBytes(vkd3dCache + QStringLiteral("/vkd3d-proton-2.13/x86/d3d12core.dll"),
                   "VKD3D_CORE");

        const QString dxvkCache = root.filePath(QStringLiteral("cache/dxvk/2.4"));
        writeBytes(dxvkCache + QStringLiteral("/dxvk-2.4/x32/dxgi.dll"), "DXVK_DXGI");

        vkiz::GameEntry game = makeGame(gameExe, vkiz::Architecture::X86);
        vkiz::InstallOptions opts;
        opts.layer = vkiz::LayerType::Vkd3dProton;
        opts.version = QStringLiteral("2.13");
        opts.layerCacheDir = vkd3dCache;
        opts.pairedDxvkLayer = vkiz::LayerType::Dxvk;
        opts.pairedDxvkVersion = QStringLiteral("2.4");
        opts.pairedDxvkCacheDir = dxvkCache;

        QVERIFY(installer.install(game, opts).success);
        QCOMPARE(readBytes(root.filePath(QStringLiteral("dx12game/d3d12.dll"))),
                 QByteArrayLiteral("VKD3D_12"));
        QCOMPARE(readBytes(root.filePath(QStringLiteral("dx12game/d3d12core.dll"))),
                 QByteArrayLiteral("VKD3D_CORE"));
        QCOMPARE(readBytes(root.filePath(QStringLiteral("dx12game/dxgi.dll"))),
                 QByteArrayLiteral("DXVK_DXGI"));

        QVERIFY(installer.uninstall(game).success);
        QVERIFY(!QFileInfo::exists(root.filePath(QStringLiteral("dx12game/d3d12.dll"))));
        QVERIFY(!QFileInfo::exists(root.filePath(QStringLiteral("dx12game/d3d12core.dll"))));
        QVERIFY(!QFileInfo::exists(root.filePath(QStringLiteral("dx12game/dxgi.dll"))));
    }

    void zinkInstallsMesaDllsAndLauncherScript() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::LayerInstaller installer(store);

        const QString gameExe = root.filePath(QStringLiteral("glgame/Game.exe"));
        writeBytes(gameExe, "exe");

        // Mesa3D places x64/ directly at archive root
        const QString mesaCache = root.filePath(QStringLiteral("cache/zink/24.2"));
        writeBytes(mesaCache + QStringLiteral("/x64/opengl32.dll"), "MESA_GL");
        writeBytes(mesaCache + QStringLiteral("/x64/libgallium_wgl.dll"), "MESA_GALLIUM");
        writeBytes(mesaCache + QStringLiteral("/x64/libglapi.dll"), "MESA_GLAPI");

        vkiz::GameEntry game = makeGame(gameExe, vkiz::Architecture::X64);
        vkiz::InstallOptions opts;
        opts.layer = vkiz::LayerType::Zink;
        opts.version = QStringLiteral("24.2");
        opts.layerCacheDir = mesaCache;
        opts.createZinkLauncherScript = true;

        QVERIFY(installer.install(game, opts).success);
        const QString batPath = root.filePath(QStringLiteral("glgame/") +
                                              QLatin1String(vkiz::LayerInstaller::kZinkLauncherScriptName));
        QVERIFY(QFileInfo::exists(batPath));
        const QString batText = QString::fromUtf8(readBytes(batPath));
        QVERIFY(batText.contains(QStringLiteral("GALLIUM_DRIVER=zink")));
        QVERIFY(batText.contains(QStringLiteral("MESA_LOADER_DRIVER_OVERRIDE=zink")));

        const QString steamOpts = vkiz::LayerInstaller::buildSteamZinkLaunchOptions();
        QVERIFY(steamOpts.contains(QStringLiteral("GALLIUM_DRIVER=zink&&")));
        QVERIFY(steamOpts.contains(QStringLiteral("MESA_LOADER_DRIVER_OVERRIDE=zink&&")));
        QVERIFY(!steamOpts.contains(QStringLiteral("zink &&")));

        QVERIFY(installer.uninstall(game).success);
        QVERIFY(!QFileInfo::exists(batPath));
        QVERIFY(!QFileInfo::exists(root.filePath(QStringLiteral("glgame/opengl32.dll"))));
    }

    void blocksAntiCheatAndSystemDirectories() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::LayerInstaller installer(store);

        const QString gameExe = root.filePath(QStringLiteral("acgame/Game.exe"));
        writeBytes(gameExe, "exe");
        const QString dxvkCache = root.filePath(QStringLiteral("cache/dxvk/2.4"));
        writeBytes(dxvkCache + QStringLiteral("/x64/d3d11.dll"), "D3D11");
        writeBytes(dxvkCache + QStringLiteral("/x64/d3d10core.dll"), "D3D10");
        writeBytes(dxvkCache + QStringLiteral("/x64/dxgi.dll"), "DXGI");

        vkiz::GameEntry acGame = makeGame(gameExe, vkiz::Architecture::X64);
        acGame.hasCompatibilityEntry = true;
        acGame.compatibility.status = vkiz::CompatibilityStatus::AntiCheatBlocked;
        acGame.compatibility.antiCheat.blocksTranslationLayers = true;

        vkiz::InstallOptions opts;
        opts.layer = vkiz::LayerType::Dxvk;
        opts.version = QStringLiteral("2.4");
        opts.layerCacheDir = dxvkCache;
        opts.installD3d9 = false;
        opts.allowAntiCheatOverride = false;

        QVERIFY(!installer.install(acGame, opts).success);

        QVERIFY(vkiz::LayerInstaller::isProtectedSystemDirectory(
            QStringLiteral("C:/Windows/System32")));
        QVERIFY(vkiz::LayerInstaller::isProtectedSystemDirectory(QStringLiteral("C:/")));
        QVERIFY(!vkiz::LayerInstaller::isProtectedSystemDirectory(gameExe));
    }

    void detectsExternalFilesAndCleansGameDirectory() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::LayerInstaller installer(store);

        const QString gameDir = root.filePath(QStringLiteral("f1game"));
        const QString exe1 = gameDir + QStringLiteral("/F1_2020.exe");
        const QString exe2 = gameDir + QStringLiteral("/F1_2020_dx12.exe");
        const QString gameData = gameDir + QStringLiteral("/keep_me.dat");
        writeBytes(exe1, "exe1");
        writeBytes(exe2, "exe2");
        writeBytes(gameData, "GAME_DATA");

        // Untracked layer DLLs + artifacts + backup
        const QString dxgi = gameDir + QStringLiteral("/dxgi.dll");
        const QString dxgiBak = dxgi + QLatin1String(vkiz::LayerInstaller::kBackupSuffix);
        const QString d3d12 = gameDir + QStringLiteral("/d3d12.dll");
        const QString conf = gameDir + QStringLiteral("/dxvk.conf");
        const QString log = gameDir + QStringLiteral("/F1_2020_dx12_dxgi.log");
        const QString cache = gameDir + QStringLiteral("/F1_2020_dx12.dxvk-cache");
        const QString zinkBat =
            gameDir + QLatin1Char('/') + QLatin1String(vkiz::LayerInstaller::kZinkLauncherScriptName);
        writeBytes(dxgi, "DXVK_DXGI");
        writeBytes(dxgiBak, "ORIG_DXGI");
        writeBytes(d3d12, "VKD3D_12");
        writeBytes(conf, "dxgi.hideNvidiaGpu = False\n");
        writeBytes(log, "info: DXVK\n");
        writeBytes(cache, "CACHE");
        writeBytes(zinkBat, "@echo off\n");

        // Track an install on exe1, then verify findInstallInDirectory matches from exe2's dir
        vkiz::InstalledLayerState st;
        st.executablePath = exe1;
        st.layer = vkiz::LayerType::Vkd3dProton;
        st.version = QStringLiteral("v2.13");
        QVERIFY(store.setInstall(st));
        vkiz::InstalledLayerState found;
        QVERIFY(store.findInstallInDirectory(gameDir, found));
        QCOMPARE(found.version, QStringLiteral("v2.13"));

        // Detect DLLs only vs full artifacts
        QCOMPARE(vkiz::LayerInstaller::findLayerFilesInDirectory(gameDir, false).size(), 2);
        QVERIFY(vkiz::LayerInstaller::findLayerFilesInDirectory(gameDir, true).size() >= 7);

        // Clean directory restores backup, removes layer artifacts, preserves game data, clears DB
        vkiz::GameEntry game = makeGame(exe2, vkiz::Architecture::X64);
        const auto res = installer.cleanGameDirectory(game);
        QVERIFY(res.success);
        QCOMPARE(readBytes(dxgi), QByteArrayLiteral("ORIG_DXGI"));
        QVERIFY(!QFileInfo::exists(dxgiBak));
        QVERIFY(!QFileInfo::exists(d3d12));
        QVERIFY(!QFileInfo::exists(conf));
        QVERIFY(!QFileInfo::exists(log));
        QVERIFY(!QFileInfo::exists(cache));
        QVERIFY(!QFileInfo::exists(zinkBat));
        QCOMPARE(readBytes(gameData), QByteArrayLiteral("GAME_DATA"));
        QVERIFY(!store.findInstallInDirectory(gameDir, found));
    }

    void dxvkSarekIntegrityRepairShaderCacheAndLaunchOptions() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        vkiz::SettingsStore store(root.filePath(QStringLiteral("cfg")));
        vkiz::LayerInstaller installer(store);

        const QString gameDir = root.filePath(QStringLiteral("legacygame"));
        const QString gameExe = gameDir + QStringLiteral("/OldGame.exe");
        const QString origD3d11 = gameDir + QStringLiteral("/d3d11.dll");
        writeBytes(gameExe, "exe");
        writeBytes(origD3d11, "ORIG_D3D11");

        const QString sarekCache = root.filePath(QStringLiteral("cache/dxvk-sarek/v1.15.0"));
        writeBytes(sarekCache + QStringLiteral("/dxvk-sarek-1.15.0/x64/d3d11.dll"), "SAREK_D3D11");
        writeBytes(sarekCache + QStringLiteral("/dxvk-sarek-1.15.0/x64/d3d10core.dll"),
                   "SAREK_D3D10");
        writeBytes(sarekCache + QStringLiteral("/dxvk-sarek-1.15.0/x64/dxgi.dll"), "SAREK_DXGI");

        vkiz::GameEntry game = makeGame(gameExe, vkiz::Architecture::X64);
        vkiz::InstallOptions opts;
        opts.layer = vkiz::LayerType::DxvkSarek;
        opts.version = QStringLiteral("v1.15.0");
        opts.layerCacheDir = sarekCache;
        opts.installD3d9 = false;
        opts.installD3d10And11 = true;
        opts.installDxgi = true;

        QVERIFY(installer.install(game, opts).success);
        QCOMPARE(game.integrity.status, vkiz::LayerIntegrityStatus::Intact);
        QVERIFY(!game.integrity.needsRepair());

        // Simulate Steam Verify overwriting d3d11.dll and deleting dxgi.dll
        writeBytes(origD3d11, "STEAM_OVERWRITTEN");
        QVERIFY(QFile::remove(gameDir + QStringLiteral("/dxgi.dll")));

        const vkiz::LayerIntegrityReport broken =
            vkiz::LayerInstaller::verifyInstallation(game.installedLayer);
        QVERIFY(broken.needsRepair());
        QCOMPARE(broken.status, vkiz::LayerIntegrityStatus::Missing);
        QCOMPARE(broken.modifiedFiles.size(), 1);
        QCOMPARE(broken.missingFiles.size(), 1);

        // Repair restores both tracked DLLs while keeping original .vulkanizator.bak untouched
        QVERIFY(installer.repair(game, sarekCache).success);
        QCOMPARE(game.integrity.status, vkiz::LayerIntegrityStatus::Intact);
        QCOMPARE(readBytes(origD3d11), QByteArrayLiteral("SAREK_D3D11"));
        QCOMPARE(readBytes(gameDir + QStringLiteral("/dxgi.dll")), QByteArrayLiteral("SAREK_DXGI"));
        QCOMPARE(readBytes(origD3d11 + QLatin1String(vkiz::LayerInstaller::kBackupSuffix)),
                 QByteArrayLiteral("ORIG_D3D11"));

        // Shader cache discovery & clear
        const QString dxvkCache = gameDir + QStringLiteral("/OldGame.dxvk-cache");
        const QString vkd3dCache = gameDir + QStringLiteral("/vkd3d-proton.cache");
        const QString keepSave = gameDir + QStringLiteral("/savegame.sav");
        writeBytes(dxvkCache, "SHADER_CACHE_1");
        writeBytes(vkd3dCache, "SHADER_CACHE_2");
        writeBytes(keepSave, "KEEP_ME");

        const vkiz::ShaderCacheInfo cacheInfo = vkiz::LayerInstaller::findShaderCacheFiles(gameDir);
        QCOMPARE(cacheInfo.files.size(), 2);
        QVERIFY(cacheInfo.totalBytes > 0);
        QVERIFY(vkiz::LayerInstaller::clearShaderCache(gameDir).success);
        QVERIFY(!QFileInfo::exists(dxvkCache));
        QVERIFY(!QFileInfo::exists(vkd3dCache));
        QCOMPARE(readBytes(keepSave), QByteArrayLiteral("KEEP_ME"));

        // Generalized Steam launch options (no space before &&) + HUD env builder
        QMap<QString, QString> userEnv;
        userEnv.insert(QStringLiteral("DXVK_HUD"), QStringLiteral("fps,api"));
        userEnv.insert(QStringLiteral("DXVK_FILTER_DEVICE_NAME"), QStringLiteral("RTX 3060"));
        const QString steamOpts = vkiz::LayerInstaller::buildSteamLaunchOptions(userEnv);
        QVERIFY(!steamOpts.contains(QStringLiteral(" &&")));
        QVERIFY(steamOpts.contains(QStringLiteral("set DXVK_HUD=fps,api&&")));
        QVERIFY(steamOpts.contains(QStringLiteral("&&%command%")));

        const QMap<QString, QString> hudEnv =
            vkiz::LayerInstaller::buildLaunchEnvironment(game, {}, /*enableHud=*/true);
        QCOMPARE(hudEnv.value(QStringLiteral("DXVK_HUD")), QStringLiteral("full"));
    }
};

QTEST_MAIN(TestLayerInstaller)
#include "test_layer_installer.moc"
