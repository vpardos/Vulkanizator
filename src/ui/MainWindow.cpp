#include "ui/MainWindow.h"

#include "ui/GameDetailsPanel.h"
#include "ui/InstallLayerDialog.h"
#include "ui/ReleaseManagerDialog.h"
#include "ui/SettingsDialog.h"

#include <QAction>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QThread>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

namespace vkiz {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent),
      m_gameDetector(m_db, m_acDetector, m_settingsStore),
      m_releaseManager(m_settingsStore.loadSettings().cacheDir),
      m_installer(m_settingsStore) {
    setWindowTitle(QStringLiteral("Vulkanizator %1").arg(QStringLiteral(VULKANIZATOR_VERSION)));
    setWindowIcon(QIcon(QStringLiteral(":/icons/vulkanizator.png")));
    resize(1120, 680);

    m_db.loadDefault();
    m_acDetector.loadDefaultSignatures();

    connect(&m_db, &CompatibilityDatabase::syncFinished, this,
            [this](bool success, const QString& message) {
                m_statusProgress->setVisible(false);
                statusBar()->showMessage(message, 6000);
                if (success) {
                    rescanGames();
                } else {
                    QMessageBox::warning(this, QStringLiteral("Database Sync Failed"), message);
                }
            });

    connect(&m_updateChecker, &AppUpdateChecker::updateCheckFinished, this,
            &MainWindow::handleUpdateCheckFinished);

    buildUi();
    rescanGames();
    // Silent background check for newer Vulkanizator releases on GitHub
    m_manualUpdateCheck = false;
    m_updateChecker.checkForUpdates();
}

MainWindow::~MainWindow() {
    m_cancelScan.store(true);
    if (m_scanThread) {
        m_scanThread->wait(5000);
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    m_cancelScan.store(true);
    if (m_scanThread && m_scanThread->isRunning()) {
        m_scanThread->wait(5000);
    }
    QMainWindow::closeEvent(event);
}

void MainWindow::buildUi() {
    auto* toolbar = addToolBar(QStringLiteral("Main"));
    toolbar->setMovable(false);

    m_rescanAction =
        toolbar->addAction(QStringLiteral("Rescan Games"), this, &MainWindow::rescanGames);
    m_addGameAction =
        toolbar->addAction(QStringLiteral("Add Game..."), this, &MainWindow::handleAddManualGame);
    toolbar->addSeparator();
    toolbar->addAction(QStringLiteral("Release Manager"), this,
                       &MainWindow::handleOpenReleaseManager);
    toolbar->addAction(QStringLiteral("Vulkan Diagnostics"), this,
                       &MainWindow::handleShowVulkanDiagnostics);
    m_syncDbAction =
        toolbar->addAction(QStringLiteral("Sync Database"), this, &MainWindow::handleSyncDatabase);
    toolbar->addAction(QStringLiteral("Check for Updates"), this,
                       &MainWindow::handleCheckForUpdates);
    toolbar->addSeparator();
    m_settingsAction =
        toolbar->addAction(QStringLiteral("Settings"), this, &MainWindow::handleOpenSettings);

    auto* central = new QWidget(this);
    auto* centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);

    // Dismissible app update banner (scoped QSS prevents border cascade to child labels)
    m_updateBannerWidget = new QWidget(central);
    m_updateBannerWidget->setObjectName(QStringLiteral("updateBannerWidget"));
    m_updateBannerWidget->setStyleSheet(QStringLiteral(
        "#updateBannerWidget { background-color: #14304a; border-bottom: 1px solid #3b82f6; }"
        "#updateBannerWidget QLabel { background: transparent; border: none; color: #dbeafe; }"));
    m_updateBannerWidget->setVisible(false);
    auto* updLayout = new QHBoxLayout(m_updateBannerWidget);
    updLayout->setContentsMargins(10, 6, 10, 6);
    m_updateBannerLabel = new QLabel(m_updateBannerWidget);
    m_updateBannerLabel->setWordWrap(true);
    auto* updOpenBtn =
        new QPushButton(QStringLiteral("Download / Release Page"), m_updateBannerWidget);
    connect(updOpenBtn, &QPushButton::clicked, this, [this]() {
        const QUrl url = m_latestReleaseUrl.isValid()
                             ? m_latestReleaseUrl
                             : QUrl(QStringLiteral(VULKANIZATOR_REPO_URL "/releases"));
        QDesktopServices::openUrl(url);
    });
    auto* updDismissBtn = new QPushButton(QStringLiteral("Dismiss"), m_updateBannerWidget);
    connect(updDismissBtn, &QPushButton::clicked, this,
            [this]() { m_updateBannerWidget->setVisible(false); });
    updLayout->addWidget(m_updateBannerLabel, 1);
    updLayout->addWidget(updOpenBtn);
    updLayout->addWidget(updDismissBtn);
    centralLayout->addWidget(m_updateBannerWidget);

    // Dismissible GPU/Vulkan driver warning banner
    m_gpuBannerWidget = new QWidget(central);
    m_gpuBannerWidget->setObjectName(QStringLiteral("gpuBannerWidget"));
    m_gpuBannerWidget->setVisible(false);
    auto* bannerLayout = new QHBoxLayout(m_gpuBannerWidget);
    bannerLayout->setContentsMargins(10, 6, 10, 6);
    m_gpuBannerLabel = new QLabel(m_gpuBannerWidget);
    m_gpuBannerLabel->setWordWrap(true);
    auto* bannerDetailsBtn =
        new QPushButton(QStringLiteral("Diagnostics"), m_gpuBannerWidget);
    connect(bannerDetailsBtn, &QPushButton::clicked, this,
            &MainWindow::handleShowVulkanDiagnostics);
    auto* bannerDismissBtn = new QPushButton(QStringLiteral("Dismiss"), m_gpuBannerWidget);
    connect(bannerDismissBtn, &QPushButton::clicked, this, [this]() {
        m_gpuBannerDismissed = true;
        m_gpuBannerWidget->setVisible(false);
    });
    bannerLayout->addWidget(m_gpuBannerLabel, 1);
    bannerLayout->addWidget(bannerDetailsBtn);
    bannerLayout->addWidget(bannerDismissBtn);
    centralLayout->addWidget(m_gpuBannerWidget);

    auto* splitter = new QSplitter(Qt::Horizontal, central);

    // Left panel: filters + game table
    auto* leftWidget = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(8, 8, 4, 8);
    leftLayout->setSpacing(6);

    auto* filterRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(leftWidget);
    m_searchEdit->setPlaceholderText(QStringLiteral("Search games..."));
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::applyFilters);

    m_statusFilter = new QComboBox(leftWidget);
    m_statusFilter->addItem(QStringLiteral("All Statuses"), QStringLiteral("all"));
    m_statusFilter->addItem(QStringLiteral("Layer Installed"), QStringLiteral("installed"));
    m_statusFilter->addItem(QStringLiteral("Compatible (DB)"), QStringLiteral("compatible"));
    m_statusFilter->addItem(QStringLiteral("Anti-Cheat Blocked"), QStringLiteral("anticheat"));
    connect(m_statusFilter, &QComboBox::currentIndexChanged, this, &MainWindow::applyFilters);

    m_sourceFilter = new QComboBox(leftWidget);
    m_sourceFilter->addItem(QStringLiteral("All Sources"), QStringLiteral("all"));
    m_sourceFilter->addItem(QStringLiteral("Steam"), static_cast<int>(GameSource::Steam));
    m_sourceFilter->addItem(QStringLiteral("Epic Games"), static_cast<int>(GameSource::Epic));
    m_sourceFilter->addItem(QStringLiteral("Custom"), static_cast<int>(GameSource::CustomFolder));
    m_sourceFilter->addItem(QStringLiteral("Manual"), static_cast<int>(GameSource::Manual));
    connect(m_sourceFilter, &QComboBox::currentIndexChanged, this, &MainWindow::applyFilters);

    filterRow->addWidget(m_searchEdit, 1);
    filterRow->addWidget(m_statusFilter);
    filterRow->addWidget(m_sourceFilter);
    leftLayout->addLayout(filterRow);

    m_gameTable = new QTableWidget(0, 5, leftWidget);
    m_gameTable->setHorizontalHeaderLabels(
        {QStringLiteral("Title"), QStringLiteral("Source"), QStringLiteral("API"),
         QStringLiteral("Layer"), QStringLiteral("Compatibility")});
    m_gameTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_gameTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_gameTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_gameTable->setAlternatingRowColors(true);
    m_gameTable->verticalHeader()->setVisible(false);
    m_gameTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_gameTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_gameTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_gameTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_gameTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);

    connect(m_gameTable, &QTableWidget::currentCellChanged, this,
            [this](int, int, int, int) { refreshDetailsForCurrentSelection(); });

    leftLayout->addWidget(m_gameTable);

    // Right panel: details inspector
    m_detailsPanel = new GameDetailsPanel(splitter);
    connect(m_detailsPanel, &GameDetailsPanel::executableSelectionChanged, this,
            &MainWindow::handleExecutableChanged);
    connect(m_detailsPanel, &GameDetailsPanel::installRequested, this,
            [this](const QString& id) { handleInstallOrUpdate(id, false); });
    connect(m_detailsPanel, &GameDetailsPanel::updateRequested, this,
            [this](const QString& id) { handleInstallOrUpdate(id, true); });
    connect(m_detailsPanel, &GameDetailsPanel::uninstallRequested, this,
            &MainWindow::handleUninstall);
    connect(m_detailsPanel, &GameDetailsPanel::cleanDirectoryRequested, this,
            &MainWindow::handleCleanDirectory);
    connect(m_detailsPanel, &GameDetailsPanel::launchZinkRequested, this,
            &MainWindow::handleLaunchZink);
    connect(m_detailsPanel, &GameDetailsPanel::openFolderRequested, this,
            &MainWindow::handleOpenGameFolder);

    splitter->addWidget(leftWidget);
    splitter->addWidget(m_detailsPanel);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    centralLayout->addWidget(splitter, 1);
    setCentralWidget(central);

    m_statusProgress = new QProgressBar(this);
    m_statusProgress->setFixedWidth(210);
    m_statusProgress->setTextVisible(true);
    m_statusProgress->setVisible(false);
    statusBar()->addPermanentWidget(m_statusProgress);
    statusBar()->showMessage(QStringLiteral("Ready."));
}

void MainWindow::setScanControlsEnabled(bool enabled) {
    if (m_rescanAction) m_rescanAction->setEnabled(enabled);
    if (m_addGameAction) m_addGameAction->setEnabled(enabled);
    if (m_syncDbAction) m_syncDbAction->setEnabled(enabled);
    if (m_settingsAction) m_settingsAction->setEnabled(enabled);
}

void MainWindow::updateGpuBanner() {
    if (m_gpuBannerDismissed || !m_vulkanProbed) {
        m_gpuBannerWidget->setVisible(false);
        return;
    }

    const PreflightResult dxvk3 =
        VulkanDiagnostics::evaluateLayerCompatibility(m_vulkanReport, LayerType::Dxvk,
                                                      QStringLiteral("v3.2.1"));
    if (dxvk3.severity == QStringLiteral("ok")) {
        m_gpuBannerWidget->setVisible(false);
        return;
    }

    QString text = QStringLiteral("<b>%1</b>").arg(dxvk3.headline.toHtmlEscaped());
    if (!dxvk3.recommendations.isEmpty()) {
        text += QStringLiteral(" — %1").arg(dxvk3.recommendations.first().toHtmlEscaped());
    }
    m_gpuBannerLabel->setText(text);
    if (dxvk3.severity == QStringLiteral("error")) {
        m_gpuBannerWidget->setStyleSheet(QStringLiteral(
            "#gpuBannerWidget { background-color: #4a161b; border-bottom: 1px solid #d93636; }"
            "#gpuBannerWidget QLabel { background: transparent; border: none; color: #ffd7d7; }"));
    } else {
        m_gpuBannerWidget->setStyleSheet(QStringLiteral(
            "#gpuBannerWidget { background-color: #4a3512; border-bottom: 1px solid #f59e0b; }"
            "#gpuBannerWidget QLabel { background: transparent; border: none; color: #fde68a; }"));
    }
    m_gpuBannerWidget->setVisible(true);
}

void MainWindow::rescanGames() {
    if (m_isScanning) {
        m_rescanQueued = true;
        return;
    }

    m_isScanning = true;
    m_cancelScan.store(false);
    setScanControlsEnabled(false);

    m_statusProgress->setRange(0, 0);
    m_statusProgress->setFormat(QStringLiteral("Scanning..."));
    m_statusProgress->setVisible(true);
    statusBar()->showMessage(QStringLiteral("Scanning installed games..."));

    const bool needVulkanProbe = !m_vulkanProbed;
    const QPointer<MainWindow> self(this);

    m_scanThread = QThread::create([this, self, needVulkanProbe]() {
        VulkanReport reportCopy;
        if (needVulkanProbe && !m_cancelScan.load()) {
            QMetaObject::invokeMethod(
                this,
                [self]() {
                    if (self) {
                        self->statusBar()->showMessage(
                            QStringLiteral("Probing Vulkan GPU & driver capabilities..."));
                    }
                },
                Qt::QueuedConnection);
            reportCopy = VulkanDiagnostics::probeSystem();
        }

        const QVector<GameEntry> games = m_gameDetector.detectAll(
            [this, self](const QString& msg, int done, int total) {
                QMetaObject::invokeMethod(
                    this,
                    [self, msg, done, total]() {
                        if (!self || !self->m_isScanning) return;
                        self->statusBar()->showMessage(msg);
                        if (total > 0) {
                            self->m_statusProgress->setRange(0, total);
                            self->m_statusProgress->setValue(done);
                            self->m_statusProgress->setFormat(
                                QStringLiteral("%1 / %2").arg(done).arg(total));
                        } else {
                            self->m_statusProgress->setRange(0, 0);
                            self->m_statusProgress->setFormat(QStringLiteral("Discovering..."));
                        }
                    },
                    Qt::QueuedConnection);
            },
            &m_cancelScan);

        QMetaObject::invokeMethod(
            this,
            [self, games, needVulkanProbe, reportCopy]() {
                if (!self) return;
                if (needVulkanProbe) {
                    self->m_vulkanReport = reportCopy;
                    self->m_vulkanProbed = true;
                    self->updateGpuBanner();
                }

                self->m_allGames = games;
                self->applyFilters();
                self->m_statusProgress->setVisible(false);
                self->m_statusProgress->setFormat(QStringLiteral("%p%"));
                self->setScanControlsEnabled(true);
                self->m_isScanning = false;

                if (!self->m_cancelScan.load()) {
                    self->statusBar()->showMessage(
                        QStringLiteral("Detected %1 game(s) • DB entries: %2 (updated %3)")
                            .arg(self->m_allGames.size())
                            .arg(self->m_db.entries().size())
                            .arg(self->m_db.updatedAt()),
                        5000);
                }

                if (self->m_rescanQueued && !self->m_cancelScan.load()) {
                    self->m_rescanQueued = false;
                    self->rescanGames();
                }
            },
            Qt::QueuedConnection);
    });

    connect(m_scanThread, &QThread::finished, m_scanThread, [this, thread = m_scanThread]() {
        if (m_scanThread == thread) {
            m_scanThread = nullptr;
        }
        thread->deleteLater();
    });
    m_scanThread->start();
}

void MainWindow::applyFilters() {
    const QString query = m_searchEdit->text().trimmed().toLower();
    const QString statusMode = m_statusFilter->currentData().toString();
    const QVariant sourceData = m_sourceFilter->currentData();

    m_visibleIndices.clear();
    for (int i = 0; i < m_allGames.size(); ++i) {
        const GameEntry& g = m_allGames[i];
        if (!query.isEmpty() && !g.title.toLower().contains(query)) {
            continue;
        }
        if (sourceData.typeId() == QMetaType::Int &&
            static_cast<int>(g.source) != sourceData.toInt()) {
            continue;
        }
        if (statusMode == QStringLiteral("installed") &&
            !g.hasInstalledLayer && !g.hasUntrackedLayerFiles()) {
            continue;
        }
        if (statusMode == QStringLiteral("compatible") &&
            (!g.hasCompatibilityEntry || g.isAntiCheatBlocked())) {
            continue;
        }
        if (statusMode == QStringLiteral("anticheat") && !g.isAntiCheatBlocked()) {
            continue;
        }
        m_visibleIndices.append(i);
    }

    m_gameTable->setRowCount(m_visibleIndices.size());
    for (int row = 0; row < m_visibleIndices.size(); ++row) {
        const GameEntry& g = m_allGames[m_visibleIndices[row]];
        m_gameTable->setItem(row, 0, new QTableWidgetItem(g.title));
        m_gameTable->setItem(row, 1, new QTableWidgetItem(gameSourceToString(g.source)));

        QString apiText = QStringLiteral("—");
        if (const ExecutableInfo* exe = g.currentExecutable()) {
            if (!exe->detectedApis.isEmpty()) {
                QStringList list;
                for (GraphicsApi a : exe->detectedApis) list << graphicsApiToString(a);
                apiText = list.join(QStringLiteral("/"));
            }
        }
        m_gameTable->setItem(row, 2, new QTableWidgetItem(apiText));

        QString layerText = QStringLiteral("—");
        QColor layerColor;
        bool hasLayerColor = false;
        if (g.hasInstalledLayer) {
            layerText = QStringLiteral("%1 %2").arg(layerTypeToString(g.installedLayer.layer),
                                                    g.installedLayer.version);
        } else if (g.hasUntrackedLayerFiles()) {
            layerText = QStringLiteral("External (%1 DLL)")
                            .arg(g.detectedExternalLayerFiles.size());
            layerColor = QColor(0xfb, 0xbf, 0x24);
            hasLayerColor = true;
        }
        auto* layerItem = new QTableWidgetItem(layerText);
        if (hasLayerColor) {
            layerItem->setForeground(layerColor);
        }
        m_gameTable->setItem(row, 3, layerItem);

        QString compatText = QStringLiteral("Unknown");
        QColor compatColor(0x9a, 0xa4, 0xbd);
        if (g.isAntiCheatBlocked()) {
            compatText = QStringLiteral("Anti-Cheat Blocked");
            compatColor = QColor(0xf8, 0x71, 0x71);
        } else if (g.hasCompatibilityEntry) {
            compatText = compatibilityStatusToString(g.compatibility.status);
            if (g.compatibility.status == CompatibilityStatus::Verified) {
                compatColor = QColor(0x4a, 0xde, 0x80);
            } else if (g.compatibility.status == CompatibilityStatus::Playable) {
                compatColor = QColor(0x60, 0xa5, 0xfa);
            } else if (g.compatibility.status == CompatibilityStatus::Issues) {
                compatColor = QColor(0xfb, 0xbf, 0x24);
            }
        }
        auto* compatItem = new QTableWidgetItem(compatText);
        compatItem->setForeground(compatColor);
        m_gameTable->setItem(row, 4, compatItem);
    }

    refreshDetailsForCurrentSelection();
}

GameEntry* MainWindow::findGameById(const QString& id) {
    for (GameEntry& g : m_allGames) {
        if (g.id == id) {
            return &g;
        }
    }
    return nullptr;
}

void MainWindow::refreshDetailsForCurrentSelection() {
    const int row = m_gameTable->currentRow();
    if (row < 0 || row >= m_visibleIndices.size()) {
        m_detailsPanel->clear();
        return;
    }
    m_detailsPanel->setGame(&m_allGames[m_visibleIndices[row]]);
}

void MainWindow::handleAddManualGame() {
    const QString exePath = QFileDialog::getOpenFileName(
        this, QStringLiteral("Select Game Executable"), {},
        QStringLiteral("Executables (*.exe);;All Files (*.*)"));
    if (exePath.isEmpty()) {
        return;
    }

    AppSettings s = m_settingsStore.loadSettings();
    if (!s.manualGameExecutables.contains(exePath, Qt::CaseInsensitive)) {
        s.manualGameExecutables.append(exePath);
        m_settingsStore.saveSettings(s);
    }
    rescanGames();
}

void MainWindow::handleOpenReleaseManager() {
    ReleaseManagerDialog dlg(m_releaseManager, this);
    dlg.exec();
}

void MainWindow::handleShowVulkanDiagnostics() {
    if (!m_vulkanProbed) {
        m_vulkanReport = VulkanDiagnostics::probeSystem();
        m_vulkanProbed = true;
        updateGpuBanner();
    }

    QStringList lines;
    if (!m_vulkanReport.loaderFound) {
        lines << QStringLiteral("<b>Vulkan Loader:</b> Not found");
        if (!m_vulkanReport.probeError.isEmpty()) {
            lines << m_vulkanReport.probeError.toHtmlEscaped();
        }
    } else {
        lines << QStringLiteral("<b>Vulkan Instance API:</b> %1")
                     .arg(m_vulkanReport.instanceApiVersion.toHtmlEscaped());
        if (m_vulkanReport.gpus.isEmpty()) {
            lines << QStringLiteral("<i>No Vulkan physical devices enumerated.</i>");
        }
        for (const VulkanGpuInfo& gpu : m_vulkanReport.gpus) {
            const QString displayClass =
                gpu.gpuClass.isEmpty() ? gpu.vendorName : gpu.gpuClass;
            lines << QStringLiteral("<hr><b>%1</b> (%2, %3)")
                         .arg(gpu.name.toHtmlEscaped(), displayClass.toHtmlEscaped(),
                              gpu.deviceType.toHtmlEscaped());
            lines << QStringLiteral("Vulkan API: <b>%1</b>  •  Driver: <b>%2</b>")
                         .arg(gpu.apiVersionString.toHtmlEscaped(),
                              gpu.driverVersionString.toHtmlEscaped());
            auto flagText = [](bool ok) {
                return ok ? QStringLiteral("<span style='color:#4ade80'>✓</span>")
                          : QStringLiteral("<span style='color:#f87171'>✗</span>");
            };
            lines << QStringLiteral("%1 VK_KHR_load_store_op_none (DXVK 3.x required)<br>"
                                    "%2 VK_EXT_graphics_pipeline_library<br>"
                                    "%3 VK_KHR_maintenance5<br>"
                                    "%4 VK_EXT_robustness2 (VKD3D-Proton)<br>"
                                    "%5 VK_EXT_descriptor_buffer")
                         .arg(flagText(gpu.hasLoadStoreOpNone),
                              flagText(gpu.hasGraphicsPipelineLibrary),
                              flagText(gpu.hasMaintenance5),
                              flagText(gpu.hasRobustness2),
                              flagText(gpu.hasDescriptorBuffer));
        }

        const PreflightResult dxvk3 = VulkanDiagnostics::evaluateLayerCompatibility(
            m_vulkanReport, LayerType::Dxvk, QStringLiteral("v3.2.1"));
        const PreflightResult dxvk2 = VulkanDiagnostics::evaluateLayerCompatibility(
            m_vulkanReport, LayerType::Dxvk, QStringLiteral("v2.4.1"));
        const PreflightResult zink26 = VulkanDiagnostics::evaluateLayerCompatibility(
            m_vulkanReport, LayerType::Zink, QStringLiteral("26.3.2"));
        lines << QStringLiteral("<hr><b>Layer Readiness:</b><br>"
                                "• DXVK 3.x / VKD3D-Proton 3.x: <b>%1</b><br>"
                                "• DXVK 2.x / VKD3D-Proton 2.x: <b>%2</b><br>"
                                "• Zink (Mesa3D 25+/26+): <b>%3</b>")
                     .arg(dxvk3.compatible ? QStringLiteral("Ready") : QStringLiteral("Driver too old"),
                          dxvk2.compatible ? QStringLiteral("Ready") : QStringLiteral("Warning"),
                          zink26.compatible ? QStringLiteral("Ready") : QStringLiteral("Driver too old"));
        if (!dxvk3.recommendations.isEmpty()) {
            lines << QStringLiteral("<br><i>%1</i>")
                         .arg(dxvk3.recommendations.first().toHtmlEscaped());
        }
    }

    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Vulkan GPU & Driver Diagnostics"));
    box.setIcon(m_vulkanReport.loaderFound ? QMessageBox::Information : QMessageBox::Warning);
    box.setTextFormat(Qt::RichText);
    box.setText(lines.join(QStringLiteral("<br>")));
    box.exec();
}

void MainWindow::handleSyncDatabase() {
    const AppSettings s = m_settingsStore.loadSettings();
    m_statusProgress->setVisible(true);
    m_statusProgress->setRange(0, 0);
    statusBar()->showMessage(QStringLiteral("Syncing compatibility database..."));
    m_db.syncFromUrl(QUrl(s.dbSyncUrl), m_settingsStore.syncedDatabasePath());
}

void MainWindow::handleCheckForUpdates() {
    m_manualUpdateCheck = true;
    statusBar()->showMessage(QStringLiteral("Checking GitHub for Vulkanizator updates..."), 5000);
    m_updateChecker.checkForUpdates();
}

void MainWindow::handleUpdateCheckFinished(const AppUpdateInfo& info,
                                           const QString& errorMessage) {
    const bool manual = m_manualUpdateCheck;
    m_manualUpdateCheck = false;

    if (!errorMessage.isEmpty()) {
        if (manual) {
            QMessageBox::warning(this, QStringLiteral("Update Check Failed"), errorMessage);
        }
        return;
    }

    if (info.noReleasesPublished) {
        if (manual) {
            QMessageBox box(this);
            box.setWindowTitle(QStringLiteral("Check for Updates"));
            box.setIcon(QMessageBox::Information);
            box.setText(QStringLiteral("No public GitHub releases have been published yet."));
            box.setInformativeText(
                QStringLiteral("You are running Vulkanizator v%1.").arg(info.currentVersion));
            auto* openBtn =
                box.addButton(QStringLiteral("Open Releases Page"), QMessageBox::ActionRole);
            box.addButton(QMessageBox::Ok);
            box.exec();
            if (box.clickedButton() == openBtn) {
                QDesktopServices::openUrl(info.htmlUrl);
            }
        }
        return;
    }

    if (info.updateAvailable) {
        m_latestReleaseUrl = info.htmlUrl.isValid()
                                 ? info.htmlUrl
                                 : QUrl(QStringLiteral(VULKANIZATOR_REPO_URL "/releases/latest"));
        m_updateBannerLabel->setText(
            QStringLiteral("<b>Update Available:</b> Vulkanizator %1 is out (current: v%2).")
                .arg(info.latestVersion.toHtmlEscaped(), info.currentVersion.toHtmlEscaped()));
        m_updateBannerWidget->setVisible(true);

        if (manual) {
            QMessageBox box(this);
            box.setWindowTitle(QStringLiteral("Update Available"));
            box.setIcon(QMessageBox::Information);
            box.setText(QStringLiteral("Vulkanizator %1 is available! (Current: v%2)")
                            .arg(info.latestVersion, info.currentVersion));
            if (!info.releaseNotes.trimmed().isEmpty()) {
                box.setDetailedText(info.releaseNotes);
            }
            auto* openBtn =
                box.addButton(QStringLiteral("Open Release Page"), QMessageBox::AcceptRole);
            box.addButton(QMessageBox::Close);
            box.exec();
            if (box.clickedButton() == openBtn) {
                QDesktopServices::openUrl(m_latestReleaseUrl);
            }
        }
        return;
    }

    if (manual) {
        QMessageBox::information(
            this, QStringLiteral("Up to Date"),
            QStringLiteral("You are running the latest version of Vulkanizator (v%1).")
                .arg(info.currentVersion));
    }
}

void MainWindow::handleOpenSettings() {
    const AppSettings current = m_settingsStore.loadSettings();
    SettingsDialog dlg(current, this);
    connect(&dlg, &SettingsDialog::syncDatabaseRequested, this, [this](const QString& url) {
        m_statusProgress->setVisible(true);
        m_statusProgress->setRange(0, 0);
        m_db.syncFromUrl(QUrl(url), m_settingsStore.syncedDatabasePath());
    });
    if (dlg.exec() == QDialog::Accepted) {
        const AppSettings updated = dlg.settings();
        m_settingsStore.saveSettings(updated);
        m_releaseManager.setCacheDir(updated.cacheDir);
        rescanGames();
    }
}

void MainWindow::handleExecutableChanged(const QString& gameId, const QString& executablePath) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    game->selectedExecutable = executablePath;
    const QString exeDir = QFileInfo(executablePath).absolutePath();
    InstalledLayerState st;
    if (m_settingsStore.findInstall(executablePath, st) ||
        m_settingsStore.findInstallInDirectory(exeDir, st)) {
        game->hasInstalledLayer = true;
        game->installedLayer = st;
    } else {
        game->hasInstalledLayer = false;
        game->installedLayer = InstalledLayerState{};
    }
    QStringList externalDlls;
    for (const QString& p : LayerInstaller::findLayerFilesInDirectory(exeDir, false)) {
        externalDlls.append(QFileInfo(p).fileName());
    }
    game->detectedExternalLayerFiles = externalDlls;
    m_detailsPanel->setGame(game);
}

void MainWindow::handleInstallOrUpdate(const QString& gameId, bool isUpdate) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;

    InstallLayerDialog dlg(*game, m_releaseManager, m_vulkanReport, isUpdate, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }

    const InstallOptions opts = dlg.selectedOptions();
    const OperationResult res =
        isUpdate ? m_installer.update(*game, opts) : m_installer.install(*game, opts);

    if (!res.success) {
        QMessageBox::critical(this, QStringLiteral("Operation Failed"), res.message);
        return;
    }

    if (!res.warnings.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Completed with Warnings"),
                             res.message + QStringLiteral("\n\n") +
                                 res.warnings.join(QLatin1Char('\n')));
    } else {
        statusBar()->showMessage(res.message, 6000);
    }
    applyFilters();
}

void MainWindow::handleUninstall(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game || !game->hasInstalledLayer) return;

    const auto reply = QMessageBox::question(
        this, QStringLiteral("Uninstall Translation Layer"),
        QStringLiteral("Uninstall %1 %2 from %3 and restore any original backed-up DLLs?")
            .arg(layerTypeToString(game->installedLayer.layer), game->installedLayer.version,
                 game->title));
    if (reply != QMessageBox::Yes) {
        return;
    }

    const OperationResult res = m_installer.uninstall(*game);
    if (!res.success) {
        QMessageBox::critical(this, QStringLiteral("Uninstall Failed"), res.message);
        return;
    }
    if (!res.warnings.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Uninstalled with Warnings"),
                             res.message + QStringLiteral("\n\n") +
                                 res.warnings.join(QLatin1Char('\n')));
    } else {
        statusBar()->showMessage(res.message, 6000);
    }
    applyFilters();
}

void MainWindow::handleCleanDirectory(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;

    const ExecutableInfo* exe = game->currentExecutable();
    const QString targetDir =
        (exe && !exe->absolutePath.isEmpty())
            ? QFileInfo(exe->absolutePath).absolutePath()
            : game->installDir;

    const QStringList found = LayerInstaller::findLayerFilesInDirectory(targetDir, true);
    if (found.isEmpty() && !game->hasInstalledLayer) {
        QMessageBox::information(
            this, QStringLiteral("Clean Game Directory"),
            QStringLiteral("No DXVK, VKD3D-Proton, or Zink files were found in:\n%1")
                .arg(targetDir));
        return;
    }

    QStringList previewNames;
    for (const QString& p : found) {
        previewNames.append(QStringLiteral("• %1").arg(QFileInfo(p).fileName()));
    }
    QString body = QStringLiteral("Remove all translation layer files from:\n%1\n\n"
                                  "Any .vulkanizator.bak backups will be restored first.\n\n")
                       .arg(targetDir);
    if (!previewNames.isEmpty()) {
        body += QStringLiteral("Files to process (%1):\n%2")
                    .arg(previewNames.size())
                    .arg(previewNames.join(QLatin1Char('\n')));
    }

    const auto reply = QMessageBox::question(
        this, QStringLiteral("Clean Game Directory — %1").arg(game->title), body,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) {
        return;
    }

    const OperationResult res = m_installer.cleanGameDirectory(*game);
    if (!res.success) {
        QMessageBox::critical(this, QStringLiteral("Clean Failed"), res.message);
        return;
    }
    if (!res.warnings.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Cleaned with Warnings"),
                             res.message + QStringLiteral("\n\n") +
                                 res.warnings.join(QLatin1Char('\n')));
    } else {
        statusBar()->showMessage(res.message, 6000);
    }
    applyFilters();
}

void MainWindow::handleLaunchZink(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    const OperationResult res = LayerInstaller::launchWithZink(*game);
    if (!res.success) {
        QMessageBox::warning(this, QStringLiteral("Launch Failed"), res.message);
    } else {
        statusBar()->showMessage(res.message, 4000);
    }
}

void MainWindow::handleOpenGameFolder(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(game->installDir));
}

} // namespace vkiz
