#pragma once

/**
 * @file MainWindow.h
 * @brief Main application window hosting the game table, filters, toolbar, and details panel.
 */

#include "core/AntiCheatDetector.h"
#include "core/AppUpdateChecker.h"
#include "core/CompatibilityDatabase.h"
#include "core/GameDetector.h"
#include "core/LayerInstaller.h"
#include "core/ReleaseManager.h"
#include "core/SettingsStore.h"
#include "core/Types.h"
#include "core/VulkanDiagnostics.h"

#include <QMainWindow>
#include <QVector>
#include <atomic>

class QAction;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QTableWidget;
class QThread;
class QWidget;

namespace vkiz {

class GameDetailsPanel;

/** @brief Top-level Qt 6 Widgets window for Vulkanizator. */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildUi();
    void rescanGames();
    void setScanControlsEnabled(bool enabled);
    void updateGpuBanner();
    void applyFilters();
    GameEntry* findGameById(const QString& id);
    void refreshDetailsForCurrentSelection();

    void handleAddManualGame();
    void handleOpenReleaseManager();
    void handleShowVulkanDiagnostics();
    void handleSyncDatabase();
    void handleCheckForUpdates();
    void handleUpdateCheckFinished(const AppUpdateInfo& info, const QString& errorMessage);
    void handleOpenSettings();

    void handleInstallOrUpdate(const QString& gameId, bool isUpdate);
    void handleUninstall(const QString& gameId);
    void handleCleanDirectory(const QString& gameId);
    void handleLaunchZink(const QString& gameId);
    void handleOpenGameFolder(const QString& gameId);
    void handleExecutableChanged(const QString& gameId, const QString& executablePath);

    SettingsStore m_settingsStore;
    CompatibilityDatabase m_db;
    AntiCheatDetector m_acDetector;
    GameDetector m_gameDetector;
    ReleaseManager m_releaseManager;
    LayerInstaller m_installer;
    AppUpdateChecker m_updateChecker;
    VulkanReport m_vulkanReport;
    bool m_vulkanProbed = false;
    bool m_manualUpdateCheck = false;
    QUrl m_latestReleaseUrl;

    QThread* m_scanThread = nullptr;
    std::atomic_bool m_cancelScan{false};
    bool m_isScanning = false;
    bool m_rescanQueued = false;
    bool m_gpuBannerDismissed = false;

    QVector<GameEntry> m_allGames;
    QVector<int> m_visibleIndices;

    QAction* m_rescanAction = nullptr;
    QAction* m_addGameAction = nullptr;
    QAction* m_syncDbAction = nullptr;
    QAction* m_settingsAction = nullptr;

    QWidget* m_updateBannerWidget = nullptr;
    QLabel* m_updateBannerLabel = nullptr;

    QWidget* m_gpuBannerWidget = nullptr;
    QLabel* m_gpuBannerLabel = nullptr;

    QLineEdit* m_searchEdit = nullptr;
    QComboBox* m_statusFilter = nullptr;
    QComboBox* m_sourceFilter = nullptr;
    QTableWidget* m_gameTable = nullptr;
    GameDetailsPanel* m_detailsPanel = nullptr;
    QProgressBar* m_statusProgress = nullptr;
};

} // namespace vkiz
