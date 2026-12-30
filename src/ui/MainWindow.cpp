#include "ui/MainWindow.h"

#include "ui/DxvkConfigDialog.h"
#include "ui/GameDetailsPanel.h"
#include "ui/GameEnvDialog.h"
#include "ui/InstallLayerDialog.h"
#include "ui/ReleaseManagerDialog.h"
#include "ui/SettingsDialog.h"

#include <QAction>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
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

    connect(&m_releaseManager, &ReleaseManager::releasesFetched, this,
            [this](LayerType layer, const QVector<ReleaseInfo>&, const QString& err) {
                refreshAvailableLayerUpdates();
                if (m_batchUpdateActive) {
                    if (!err.isEmpty()) {
                        statusBar()->showMessage(err, 5000);
                    }
                    m_pendingBatchFetchLayers.remove(static_cast<int>(layer));
                    if (m_pendingBatchFetchLayers.isEmpty()) {
                        continueBatchUpdateAfterFetch();
                    }
                }
            });

    connect(&m_releaseManager, &ReleaseManager::downloadProgress, this,
            [this](LayerType layer, const QString& version, qint64 rec, qint64 tot) {
                if (!m_batchUpdateActive) return;
                m_statusProgress->setVisible(true);
                if (tot > 0) {
                    m_statusProgress->setRange(0, 100);
                    m_statusProgress->setValue(static_cast<int>((rec * 100) / tot));
                } else {
                    m_statusProgress->setRange(0, 0);
                }
                statusBar()->showMessage(QStringLiteral("Downloading %1 %2...")
                                             .arg(layerTypeToString(layer), version));
            });

    connect(&m_releaseManager, &ReleaseManager::downloadFinished, this,
            [this](LayerType layer, const QString& version, bool success, const QString& msg) {
                if (!m_batchUpdateActive) return;
                const QString key = QStringLiteral("%1:%2").arg(layerTypeToId(layer), version);
                if (key != m_batchActiveDownloadKey) return;
                m_batchActiveDownloadKey.clear();
                if (!success) {
                    statusBar()->showMessage(msg, 6000);
                }
                startNextBatchDownloadOrApply();
            });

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
    m_updateAllAction = toolbar->addAction(QStringLiteral("Update All Layers"), this,
                                           &MainWindow::handleUpdateAllLayers);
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
    m_statusFilter->addItem(QStringLiteral("Needs Repair / Update"), QStringLiteral("attention"));
    m_statusFilter->addItem(QStringLiteral("Compatible (DB)"), QStringLiteral("compatible"));
    m_statusFilter->addItem(QStringLiteral("Anti-Cheat Blocked"), QStringLiteral("anticheat"));
    connect(m_statusFilter, &QComboBox::currentIndexChanged, this, &MainWindow::applyFilters);

    m_sourceFilter = new QComboBox(leftWidget);
    m_sourceFilter->addItem(QStringLiteral("All Sources"), QStringLiteral("all"));
    m_sourceFilter->addItem(QStringLiteral("Steam"), static_cast<int>(GameSource::Steam));
    m_sourceFilter->addItem(QStringLiteral("Epic Games"), static_cast<int>(GameSource::Epic));
    m_sourceFilter->addItem(QStringLiteral("GOG Galaxy"), static_cast<int>(GameSource::Gog));
    m_sourceFilter->addItem(QStringLiteral("Ubisoft Connect"),
                            static_cast<int>(GameSource::Ubisoft));
    m_sourceFilter->addItem(QStringLiteral("EA App"), static_cast<int>(GameSource::EaApp));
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
    connect(m_detailsPanel, &GameDetailsPanel::repairRequested, this,
            &MainWindow::handleRepairLayer);
    connect(m_detailsPanel, &GameDetailsPanel::uninstallRequested, this,
            &MainWindow::handleUninstall);
    connect(m_detailsPanel, &GameDetailsPanel::cleanDirectoryRequested, this,
            &MainWindow::handleCleanDirectory);
    connect(m_detailsPanel, &GameDetailsPanel::editDxvkConfRequested, this,
            &MainWindow::handleEditDxvkConf);
    connect(m_detailsPanel, &GameDetailsPanel::clearShaderCacheRequested, this,
            &MainWindow::handleClearShaderCache);
    connect(m_detailsPanel, &GameDetailsPanel::launchGameRequested, this,
            &MainWindow::handleLaunchGame);
    connect(m_detailsPanel, &GameDetailsPanel::editEnvVarsRequested, this,
            &MainWindow::handleEditEnvVars);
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
    if (m_updateAllAction) m_updateAllAction->setEnabled(enabled && !m_batchUpdateActive);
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
                self->refreshAvailableLayerUpdates();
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
                    if (!self->m_initialLayerCheckDone) {
                        self->m_initialLayerCheckDone = true;
                        self->triggerBackgroundLayerUpdateChecks();
                    }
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
        if (statusMode == QStringLiteral("attention") &&
            !(g.hasInstalledLayer &&
              (g.integrity.needsRepair() || !g.availableUpdateVersion.isEmpty()))) {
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
            if (g.integrity.needsRepair()) {
                layerText += QStringLiteral(" [Repair Needed]");
                layerColor = QColor(0xfb, 0xbf, 0x24);
                hasLayerColor = true;
            } else if (!g.availableUpdateVersion.isEmpty()) {
                layerText += QStringLiteral(" -> %1").arg(g.availableUpdateVersion);
                layerColor = QColor(0x60, 0xa5, 0xfa);
                hasLayerColor = true;
            }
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
    const GameEntry& g = m_allGames[m_visibleIndices[row]];
    m_detailsPanel->setGame(&g, m_settingsStore.envVarsForGame(g.id));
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
        const PreflightResult dxvkSarek = VulkanDiagnostics::evaluateLayerCompatibility(
            m_vulkanReport, LayerType::DxvkSarek, QStringLiteral("v1.15.0"));
        const PreflightResult zink26 = VulkanDiagnostics::evaluateLayerCompatibility(
            m_vulkanReport, LayerType::Zink, QStringLiteral("26.3.2"));
        lines << QStringLiteral("<hr><b>Layer Readiness:</b><br>"
                                "• DXVK 3.x / VKD3D-Proton 3.x: <b>%1</b><br>"
                                "• DXVK 2.x / VKD3D-Proton 2.x: <b>%2</b><br>"
                                "• DXVK-Sarek (Vulkan 1.1+ legacy GPUs): <b>%3</b><br>"
                                "• Zink (Mesa3D 25+/26+): <b>%4</b>")
                     .arg(dxvk3.compatible ? QStringLiteral("Ready") : QStringLiteral("Driver too old"),
                          dxvk2.compatible ? QStringLiteral("Ready") : QStringLiteral("Warning"),
                          dxvkSarek.compatible ? QStringLiteral("Ready") : QStringLiteral("Warning"),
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
    m_settingsStore.setSelectedExecutableForGame(gameId, executablePath);
    const QString exeDir = QFileInfo(executablePath).absolutePath();
    InstalledLayerState st;
    if (m_settingsStore.findInstall(executablePath, st) ||
        m_settingsStore.findInstallInDirectory(exeDir, st)) {
        game->hasInstalledLayer = true;
        game->installedLayer = st;
        game->integrity = LayerInstaller::verifyInstallation(st);
    } else {
        game->hasInstalledLayer = false;
        game->installedLayer = InstalledLayerState{};
        game->integrity = LayerIntegrityReport{};
    }
    QStringList externalDlls;
    for (const QString& p : LayerInstaller::findLayerFilesInDirectory(exeDir, false)) {
        externalDlls.append(QFileInfo(p).fileName());
    }
    game->detectedExternalLayerFiles = externalDlls;
    refreshAvailableLayerUpdates();
    m_detailsPanel->setGame(game, m_settingsStore.envVarsForGame(game->id));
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
    refreshAvailableLayerUpdates();
    applyFilters();
}

void MainWindow::handleRepairLayer(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game || !game->hasInstalledLayer) return;

    const InstalledLayerState& s = game->installedLayer;
    const QString layerCacheDir = m_releaseManager.versionCacheDir(s.layer, s.version);
    const QString pairedCacheDir =
        s.hasPairedDxvk
            ? m_releaseManager.versionCacheDir(s.pairedDxvkLayer, s.pairedDxvkVersion)
            : QString();

    const OperationResult res = m_installer.repair(*game, layerCacheDir, pairedCacheDir);
    if (!res.success) {
        const auto reply = QMessageBox::question(
            this, QStringLiteral("Repair Layer"),
            res.message + QStringLiteral("\n\nWould you like to open the Update Layer dialog to "
                                         "re-download or select another cached version?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (reply == QMessageBox::Yes) {
            handleInstallOrUpdate(gameId, true);
        }
        return;
    }

    if (!res.warnings.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Repaired with Warnings"),
                             res.message + QStringLiteral("\n\n") +
                                 res.warnings.join(QLatin1Char('\n')));
    } else {
        statusBar()->showMessage(res.message, 6000);
    }
    applyFilters();
}

void MainWindow::handleEditDxvkConf(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    const ExecutableInfo* exe = game->currentExecutable();
    if (!exe || exe->absolutePath.isEmpty()) return;

    const QString confPath = QFileInfo(exe->absolutePath).absolutePath() + QStringLiteral("/dxvk.conf");
    DxvkConfigDialog dlg(game->title, confPath, this);
    if (dlg.exec() == QDialog::Accepted) {
        statusBar()->showMessage(QStringLiteral("Saved dxvk.conf for %1.").arg(game->title), 4000);
    }
}

void MainWindow::handleClearShaderCache(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    const ExecutableInfo* exe = game->currentExecutable();
    const QString targetDir =
        (exe && !exe->absolutePath.isEmpty()) ? QFileInfo(exe->absolutePath).absolutePath()
                                              : game->installDir;

    const ShaderCacheInfo info = LayerInstaller::findShaderCacheFiles(targetDir);
    if (info.files.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Shader Cache"),
                                 QStringLiteral("No shader cache files found for %1.").arg(game->title));
        return;
    }

    const double mb = static_cast<double>(info.totalBytes) / (1024.0 * 1024.0);
    const auto reply = QMessageBox::question(
        this, QStringLiteral("Clear Shader Cache — %1").arg(game->title),
        QStringLiteral("Delete %1 shader cache file(s) (%2 MB) from:\n%3")
            .arg(info.files.size())
            .arg(mb, 0, 'f', 2)
            .arg(targetDir));
    if (reply != QMessageBox::Yes) return;

    const OperationResult res = LayerInstaller::clearShaderCache(targetDir);
    if (!res.success) {
        QMessageBox::warning(this, QStringLiteral("Clear Shader Cache Failed"), res.message);
        return;
    }
    statusBar()->showMessage(res.message, 5000);
    refreshDetailsForCurrentSelection();
}

void MainWindow::handleLaunchGame(const QString& gameId, bool withHud) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    const QMap<QString, QString> userEnv = m_settingsStore.envVarsForGame(game->id);
    const QMap<QString, QString> effectiveEnv =
        LayerInstaller::buildLaunchEnvironment(*game, userEnv, withHud);
    const OperationResult res = LayerInstaller::launchGame(*game, effectiveEnv);
    if (!res.success) {
        QMessageBox::warning(this, QStringLiteral("Launch Failed"), res.message);
    } else {
        statusBar()->showMessage(
            withHud ? QStringLiteral("%1 (temporary HUD/diagnostic overlay enabled)").arg(res.message)
                    : res.message,
            5000);
    }
}

void MainWindow::handleEditEnvVars(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    const QMap<QString, QString> current = m_settingsStore.envVarsForGame(game->id);
    GameEnvDialog dlg(*game, current, m_vulkanReport, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_settingsStore.setEnvVarsForGame(game->id, dlg.envVars());
        statusBar()->showMessage(
            QStringLiteral("Saved environment variables for %1.").arg(game->title), 4000);
        refreshDetailsForCurrentSelection();
    }
}

void MainWindow::triggerBackgroundLayerUpdateChecks() {
    QSet<int> layersToFetch;
    for (const GameEntry& g : m_allGames) {
        if (g.hasInstalledLayer) {
            layersToFetch.insert(static_cast<int>(g.installedLayer.layer));
        }
    }
    for (int raw : layersToFetch) {
        const auto layer = static_cast<LayerType>(raw);
        if (m_releaseManager.fetchedReleases(layer).isEmpty()) {
            m_releaseManager.fetchReleases(layer);
        }
    }
}

void MainWindow::refreshAvailableLayerUpdates() {
    bool changed = false;
    for (GameEntry& g : m_allGames) {
        QString nextVer;
        if (g.hasInstalledLayer) {
            const auto& s = g.installedLayer;
            const QVector<ReleaseInfo> releases = m_releaseManager.fetchedReleases(s.layer);
            const QString pairedVer = s.hasPairedDxvk ? s.pairedDxvkVersion : QString();
            if (const ReleaseInfo* best = ReleaseManager::findBestCompatibleUpdate(
                    releases, s.version, s.layer, m_vulkanReport, pairedVer)) {
                nextVer = best->version;
            }
        }
        if (g.availableUpdateVersion != nextVer) {
            g.availableUpdateVersion = nextVer;
            changed = true;
        }
    }
    if (changed && !m_isScanning) {
        applyFilters();
    }
}

void MainWindow::handleUpdateAllLayers() {
    if (m_batchUpdateActive || m_isScanning) {
        return;
    }

    QSet<int> installedLayers;
    for (const GameEntry& g : m_allGames) {
        if (g.hasInstalledLayer) {
            installedLayers.insert(static_cast<int>(g.installedLayer.layer));
        }
    }
    if (installedLayers.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("Update All Layers"),
            QStringLiteral("No Vulkanizator-managed translation layers are installed yet."));
        return;
    }

    m_batchUpdateActive = true;
    m_pendingBatchFetchLayers = installedLayers;
    m_batchUpgrades.clear();
    m_batchDownloadQueue.clear();
    m_batchActiveDownloadKey.clear();
    setScanControlsEnabled(false);

    m_statusProgress->setVisible(true);
    m_statusProgress->setRange(0, 0);
    m_statusProgress->setFormat(QStringLiteral("Checking updates..."));
    statusBar()->showMessage(QStringLiteral("Checking upstream releases for installed layers..."));

    for (int raw : installedLayers) {
        m_releaseManager.fetchReleases(static_cast<LayerType>(raw));
    }
}

void MainWindow::continueBatchUpdateAfterFetch() {
    m_statusProgress->setVisible(false);
    m_statusProgress->setFormat(QStringLiteral("%p%"));

    m_batchUpgrades.clear();
    QStringList summaryLines;
    bool hasAntiCheatGame = false;

    for (const GameEntry& g : m_allGames) {
        if (!g.hasInstalledLayer) continue;
        const auto& s = g.installedLayer;
        const QVector<ReleaseInfo> releases = m_releaseManager.fetchedReleases(s.layer);
        const QString pairedVer = s.hasPairedDxvk ? s.pairedDxvkVersion : QString();
        const ReleaseInfo* best = ReleaseManager::findBestCompatibleUpdate(
            releases, s.version, s.layer, m_vulkanReport, pairedVer);
        if (!best) continue;

        if (g.isAntiCheatBlocked()) {
            hasAntiCheatGame = true;
        }
        PendingBatchUpgrade up;
        up.gameId = g.id;
        up.layer = s.layer;
        up.targetVersion = best->version;
        up.release = *best;
        m_batchUpgrades.append(up);
        summaryLines << QStringLiteral("• %1: %2 %3 -> %4%5")
                            .arg(g.title, layerTypeToString(s.layer), s.version, best->version,
                                 g.isAntiCheatBlocked() ? QStringLiteral(" [Anti-Cheat]")
                                                        : QString());
    }

    if (m_batchUpgrades.isEmpty()) {
        finishBatchUpdate();
        QMessageBox::information(
            this, QStringLiteral("Update All Layers"),
            QStringLiteral("All installed translation layers are already at the latest version "
                           "compatible with your GPU driver."));
        return;
    }

    QString prompt =
        QStringLiteral("Driver-compatible updates are available for %1 game(s):\n\n%2\n\n"
                       "Proceed to download any missing versions and update them?")
            .arg(m_batchUpgrades.size())
            .arg(summaryLines.join(QLatin1Char('\n')));
    if (hasAntiCheatGame) {
        prompt += QStringLiteral(
            "\n\nNote: Games marked [Anti-Cheat] already have a user-overridden layer installed "
            "and will be skipped unless you update them individually.");
    }

    const auto reply = QMessageBox::question(
        this, QStringLiteral("Update All Layers"), prompt,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (reply != QMessageBox::Yes) {
        finishBatchUpdate();
        return;
    }

    // Filter out anti-cheat blocked titles to preserve the mandatory explicit per-game safety gate
    QVector<PendingBatchUpgrade> filtered;
    QSet<QString> seenDownloads;
    for (const PendingBatchUpgrade& up : m_batchUpgrades) {
        const GameEntry* g = findGameById(up.gameId);
        if (!g || g->isAntiCheatBlocked()) continue;
        filtered.append(up);

        const QString sanitized = ReleaseManager::sanitizeVersionName(up.targetVersion);
        const bool alreadyCached = m_releaseManager.cachedVersions(up.layer).contains(sanitized);
        const QString dlKey = QStringLiteral("%1:%2").arg(layerTypeToId(up.layer), up.targetVersion);
        if (!alreadyCached && !seenDownloads.contains(dlKey)) {
            seenDownloads.insert(dlKey);
            m_batchDownloadQueue.append(up.release);
        }
    }
    m_batchUpgrades = filtered;
    if (m_batchUpgrades.isEmpty()) {
        finishBatchUpdate();
        statusBar()->showMessage(
            QStringLiteral("No eligible non-anti-cheat games to batch update."), 5000);
        return;
    }

    startNextBatchDownloadOrApply();
}

void MainWindow::startNextBatchDownloadOrApply() {
    if (!m_batchDownloadQueue.isEmpty()) {
        const ReleaseInfo next = m_batchDownloadQueue.takeFirst();
        m_batchActiveDownloadKey =
            QStringLiteral("%1:%2").arg(layerTypeToId(next.layer), next.version);
        m_statusProgress->setVisible(true);
        m_statusProgress->setRange(0, 0);
        statusBar()->showMessage(QStringLiteral("Downloading %1 %2...")
                                     .arg(layerTypeToString(next.layer), next.version));
        m_releaseManager.downloadAndExtract(next);
        return;
    }

    // All downloads complete — apply updates while preserving existing DLL choices, backups & conf
    int updatedCount = 0;
    QStringList failures;
    for (const PendingBatchUpgrade& up : m_batchUpgrades) {
        GameEntry* game = findGameById(up.gameId);
        if (!game || !game->hasInstalledLayer) continue;

        const InstalledLayerState prev = game->installedLayer;
        InstallOptions opts;
        opts.layer = up.layer;
        opts.version = ReleaseManager::sanitizeVersionName(up.targetVersion);
        opts.layerCacheDir = m_releaseManager.versionCacheDir(opts.layer, opts.version);
        opts.preserveExistingDxvkConf = true;
        opts.writeDxvkConf = false;
        opts.createZinkLauncherScript = false;

        // Preserve which DXVK DLLs were originally installed
        if (opts.layer == LayerType::Dxvk || opts.layer == LayerType::DxvkGplAsync ||
            opts.layer == LayerType::DxvkSarek) {
            opts.installD3d8 = false;
            opts.installD3d9 = false;
            opts.installD3d10And11 = false;
            opts.installDxgi = false;
            for (auto it = prev.installedFiles.constBegin(); it != prev.installedFiles.constEnd();
                 ++it) {
                const QString fn = QFileInfo(it.key()).fileName().toLower();
                if (fn == QStringLiteral("d3d8.dll")) opts.installD3d8 = true;
                if (fn == QStringLiteral("d3d9.dll")) opts.installD3d9 = true;
                if (fn == QStringLiteral("d3d10core.dll") || fn == QStringLiteral("d3d11.dll")) {
                    opts.installD3d10And11 = true;
                }
                if (fn == QStringLiteral("dxgi.dll")) opts.installDxgi = true;
            }
        } else if (opts.layer == LayerType::Vkd3dProton) {
            opts.pairedDxvkLayer = prev.pairedDxvkLayer;
            opts.pairedDxvkVersion = prev.pairedDxvkVersion;
            opts.pairedDxvkCacheDir =
                m_releaseManager.versionCacheDir(prev.pairedDxvkLayer, prev.pairedDxvkVersion);
        }

        const OperationResult res = m_installer.update(*game, opts);
        if (res.success) {
            ++updatedCount;
        } else {
            failures << QStringLiteral("• %1: %2").arg(game->title, res.message);
        }
    }

    finishBatchUpdate();
    refreshAvailableLayerUpdates();
    applyFilters();

    QString summary = QStringLiteral("Updated %1 game(s).").arg(updatedCount);
    if (!failures.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Update All Completed with Errors"),
                             summary + QStringLiteral("\n\nFailures:\n") +
                                 failures.join(QLatin1Char('\n')));
    } else {
        statusBar()->showMessage(summary, 6000);
        QMessageBox::information(this, QStringLiteral("Update All Layers"), summary);
    }
}

void MainWindow::finishBatchUpdate() {
    m_batchUpdateActive = false;
    m_pendingBatchFetchLayers.clear();
    m_batchUpgrades.clear();
    m_batchDownloadQueue.clear();
    m_batchActiveDownloadKey.clear();
    m_statusProgress->setVisible(false);
    m_statusProgress->setFormat(QStringLiteral("%p%"));
    setScanControlsEnabled(!m_isScanning);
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

void MainWindow::handleOpenGameFolder(const QString& gameId) {
    GameEntry* game = findGameById(gameId);
    if (!game) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(game->installDir));
}

} // namespace vkiz
