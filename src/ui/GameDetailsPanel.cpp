#include "ui/GameDetailsPanel.h"

#include "core/LayerInstaller.h"
#include "core/LayerLogInspector.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVariant>
#include <QVBoxLayout>

namespace vkiz {

GameDetailsPanel::GameDetailsPanel(QWidget* parent) : QWidget(parent) {
    buildUi();
    clear();
}

void GameDetailsPanel::buildUi() {
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    m_placeholderLabel =
        new QLabel(QStringLiteral("Select a game from the list to inspect its graphics API,\n"
                                  "anti-cheat status, and Vulkan translation layers."),
                   this);
    m_placeholderLabel->setAlignment(Qt::AlignCenter);
    m_placeholderLabel->setStyleSheet(QStringLiteral("color: #7c87a3; font-size: 10.5pt;"));
    outerLayout->addWidget(m_placeholderLabel);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    m_contentWidget = new QWidget(scroll);
    auto* layout = new QVBoxLayout(m_contentWidget);
    layout->setContentsMargins(12, 10, 12, 12);
    layout->setSpacing(10);

    // Header
    m_titleLabel = new QLabel(m_contentWidget);
    m_titleLabel->setStyleSheet(QStringLiteral("font-size: 14pt; font-weight: 700;"));
    m_titleLabel->setWordWrap(true);
    layout->addWidget(m_titleLabel);

    m_sourceAndPathLabel = new QLabel(m_contentWidget);
    m_sourceAndPathLabel->setStyleSheet(QStringLiteral("color: #9aa4bd; font-size: 8.8pt;"));
    m_sourceAndPathLabel->setWordWrap(true);
    m_sourceAndPathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_sourceAndPathLabel);

    // Anti-cheat / Compatibility Banner
    m_bannerLabel = new QLabel(m_contentWidget);
    m_bannerLabel->setWordWrap(true);
    m_bannerLabel->setVisible(false);
    layout->addWidget(m_bannerLabel);

    // Executable info group
    auto* exeGroup = new QGroupBox(QStringLiteral("Executable & Graphics API"), m_contentWidget);
    auto* exeForm = new QFormLayout(exeGroup);
    exeForm->setLabelAlignment(Qt::AlignRight);
    exeForm->setSpacing(6);

    m_exeCombo = new QComboBox(exeGroup);
    connect(m_exeCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_updatingExeCombo || idx < 0 || m_currentGameId.isEmpty()) {
            return;
        }
        emit executableSelectionChanged(m_currentGameId, m_exeCombo->itemData(idx).toString());
    });
    exeForm->addRow(QStringLiteral("Target EXE:"), m_exeCombo);

    m_archLabel = new QLabel(exeGroup);
    exeForm->addRow(QStringLiteral("Architecture:"), m_archLabel);

    m_apisLabel = new QLabel(exeGroup);
    exeForm->addRow(QStringLiteral("Detected APIs:"), m_apisLabel);

    m_dllsLabel = new QLabel(exeGroup);
    m_dllsLabel->setWordWrap(true);
    m_dllsLabel->setStyleSheet(QStringLiteral("color: #9aa4bd;"));
    exeForm->addRow(QStringLiteral("Graphics Imports:"), m_dllsLabel);
    layout->addWidget(exeGroup);

    // Compatibility DB group
    m_compatGroup = new QGroupBox(QStringLiteral("Compatibility Database"), m_contentWidget);
    auto* compatForm = new QFormLayout(m_compatGroup);
    compatForm->setLabelAlignment(Qt::AlignRight);
    compatForm->setSpacing(6);

    m_compatStatusLabel = new QLabel(m_compatGroup);
    compatForm->addRow(QStringLiteral("Status:"), m_compatStatusLabel);

    m_compatRecLabel = new QLabel(m_compatGroup);
    compatForm->addRow(QStringLiteral("Recommended:"), m_compatRecLabel);

    m_compatNotesLabel = new QLabel(m_compatGroup);
    m_compatNotesLabel->setWordWrap(true);
    compatForm->addRow(QStringLiteral("Notes:"), m_compatNotesLabel);
    layout->addWidget(m_compatGroup);

    // Installed layer & actions group
    m_installedGroup = new QGroupBox(QStringLiteral("Translation Layer"), m_contentWidget);
    auto* instLayout = new QVBoxLayout(m_installedGroup);
    instLayout->setSpacing(8);

    m_installedSummaryLabel = new QLabel(m_installedGroup);
    m_installedSummaryLabel->setWordWrap(true);
    instLayout->addWidget(m_installedSummaryLabel);

    m_integrityLabel = new QLabel(m_installedGroup);
    m_integrityLabel->setWordWrap(true);
    m_integrityLabel->setVisible(false);
    instLayout->addWidget(m_integrityLabel);

    m_installedFilesLabel = new QLabel(m_installedGroup);
    m_installedFilesLabel->setWordWrap(true);
    m_installedFilesLabel->setStyleSheet(QStringLiteral("color: #9aa4bd; font-size: 8.6pt;"));
    instLayout->addWidget(m_installedFilesLabel);

    m_shaderCacheLabel = new QLabel(m_installedGroup);
    m_shaderCacheLabel->setWordWrap(true);
    m_shaderCacheLabel->setStyleSheet(QStringLiteral("color: #9aa4bd; font-size: 8.6pt;"));
    instLayout->addWidget(m_shaderCacheLabel);

    auto* btnRow1 = new QHBoxLayout();
    m_installBtn = new QPushButton(QStringLiteral("Install Layer"), m_installedGroup);
    m_installBtn->setObjectName(QStringLiteral("primaryButton"));
    connect(m_installBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit installRequested(m_currentGameId);
    });

    m_updateBtn = new QPushButton(QStringLiteral("Update Layer"), m_installedGroup);
    connect(m_updateBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit updateRequested(m_currentGameId);
    });

    m_repairBtn = new QPushButton(QStringLiteral("Repair Layer"), m_installedGroup);
    m_repairBtn->setObjectName(QStringLiteral("primaryButton"));
    m_repairBtn->setVisible(false);
    connect(m_repairBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit repairRequested(m_currentGameId);
    });

    m_uninstallBtn = new QPushButton(QStringLiteral("Uninstall"), m_installedGroup);
    m_uninstallBtn->setObjectName(QStringLiteral("dangerButton"));
    connect(m_uninstallBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit uninstallRequested(m_currentGameId);
    });

    btnRow1->addWidget(m_installBtn);
    btnRow1->addWidget(m_updateBtn);
    btnRow1->addWidget(m_repairBtn);
    btnRow1->addWidget(m_uninstallBtn);
    btnRow1->addStretch();
    instLayout->addLayout(btnRow1);

    auto* btnRow2 = new QHBoxLayout();
    m_editConfBtn = new QPushButton(QStringLiteral("Edit dxvk.conf"), m_installedGroup);
    m_editConfBtn->setToolTip(
        QStringLiteral("Open visual editor for dxvk.conf (HUD, FPS cap, VSync, async, custom)."));
    connect(m_editConfBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit editDxvkConfRequested(m_currentGameId);
    });

    m_clearCacheBtn = new QPushButton(QStringLiteral("Clear Shader Cache"), m_installedGroup);
    m_clearCacheBtn->setToolTip(
        QStringLiteral("Delete *.dxvk-cache, vkd3d-proton.cache*, and Mesa shader caches."));
    connect(m_clearCacheBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit clearShaderCacheRequested(m_currentGameId);
    });

    m_cleanDirBtn = new QPushButton(QStringLiteral("Clean Directory"), m_installedGroup);
    m_cleanDirBtn->setObjectName(QStringLiteral("dangerButton"));
    m_cleanDirBtn->setToolTip(
        QStringLiteral("Remove all DXVK, DXVK-Sarek, VKD3D-Proton, and Zink DLLs, configs, "
                       "caches, and logs from the executable folder and restore backups."));
    connect(m_cleanDirBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit cleanDirectoryRequested(m_currentGameId);
    });

    m_openFolderBtn = new QPushButton(QStringLiteral("Open Folder"), m_installedGroup);
    connect(m_openFolderBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit openFolderRequested(m_currentGameId);
    });

    btnRow2->addWidget(m_editConfBtn);
    btnRow2->addWidget(m_clearCacheBtn);
    btnRow2->addWidget(m_cleanDirBtn);
    btnRow2->addStretch();
    btnRow2->addWidget(m_openFolderBtn);
    instLayout->addLayout(btnRow2);
    layout->addWidget(m_installedGroup);

    // Generalized Launch & Environment helper group (works for all layers & custom env vars)
    m_launchGroup = new QGroupBox(QStringLiteral("Launch, HUD Test & Environment"),
                                  m_contentWidget);
    auto* launchLayout = new QVBoxLayout(m_launchGroup);
    launchLayout->setSpacing(6);

    m_envSummaryLabel = new QLabel(m_launchGroup);
    m_envSummaryLabel->setWordWrap(true);
    m_envSummaryLabel->setStyleSheet(
        QStringLiteral("font-family: Consolas, monospace; font-size: 8.6pt; "
                       "background: #141720; padding: 6px; border-radius: 4px;"));
    m_envSummaryLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    launchLayout->addWidget(m_envSummaryLabel);

    m_zinkScriptStatusLabel = new QLabel(m_launchGroup);
    m_zinkScriptStatusLabel->setStyleSheet(QStringLiteral("color: #9aa4bd; font-size: 8.6pt;"));
    m_zinkScriptStatusLabel->setVisible(false);
    launchLayout->addWidget(m_zinkScriptStatusLabel);

    auto* launchBtnRow = new QHBoxLayout();
    m_launchBtn = new QPushButton(QStringLiteral("Launch Game"), m_launchGroup);
    m_launchBtn->setObjectName(QStringLiteral("primaryButton"));
    connect(m_launchBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit launchGameRequested(m_currentGameId, false);
    });

    m_testHudBtn = new QPushButton(QStringLiteral("Test with HUD"), m_launchGroup);
    m_testHudBtn->setToolTip(QStringLiteral(
        "Launch temporarily with DXVK_HUD / VKD3D_DEBUG / GALLIUM_HUD enabled to confirm "
        "which graphics API and translation layer are active."));
    connect(m_testHudBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit launchGameRequested(m_currentGameId, true);
    });

    m_editEnvBtn = new QPushButton(QStringLiteral("Env Vars..."), m_launchGroup);
    connect(m_editEnvBtn, &QPushButton::clicked, this, [this]() {
        if (!m_currentGameId.isEmpty()) emit editEnvVarsRequested(m_currentGameId);
    });

    m_copySteamOptsBtn =
        new QPushButton(QStringLiteral("Copy Steam Launch Options"), m_launchGroup);
    connect(m_copySteamOptsBtn, &QPushButton::clicked, this, [this]() {
        if (!m_hasCurrentGame) return;
        const QMap<QString, QString> effective = LayerInstaller::buildLaunchEnvironment(
            m_currentGame, m_currentUserEnv, /*enableHud=*/false);
        QString opts = LayerInstaller::buildSteamLaunchOptions(effective);
        if (opts.isEmpty()) {
            const bool isOpenGl =
                m_currentGame.currentExecutable() &&
                m_currentGame.currentExecutable()->detectedApis.contains(GraphicsApi::OpenGL);
            if (isOpenGl) {
                opts = LayerInstaller::buildSteamZinkLaunchOptions();
            }
        }
        if (opts.isEmpty()) {
            QMessageBox::information(
                this, QStringLiteral("Steam Launch Options"),
                QStringLiteral("No environment variables are configured for this game yet. "
                               "Click \"Env Vars...\" to configure DXVK_HUD, GPU filter, or "
                               "custom variables."));
            return;
        }
        QApplication::clipboard()->setText(opts);
    });

    launchBtnRow->addWidget(m_launchBtn);
    launchBtnRow->addWidget(m_testHudBtn);
    launchBtnRow->addWidget(m_editEnvBtn);
    launchBtnRow->addWidget(m_copySteamOptsBtn);
    launchBtnRow->addStretch();
    launchLayout->addLayout(launchBtnRow);
    layout->addWidget(m_launchGroup);

    // Translation layer log viewer group
    m_logsGroup = new QGroupBox(QStringLiteral("Translation Layer Logs (DXVK / VKD3D / Zink)"),
                                m_contentWidget);
    auto* logsLayout = new QVBoxLayout(m_logsGroup);
    logsLayout->setSpacing(6);

    auto* logBar = new QHBoxLayout();
    m_logCombo = new QComboBox(m_logsGroup);
    m_logCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_logCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!m_updatingLogCombo) {
            displaySelectedLog();
        }
    });

    m_refreshLogsBtn = new QPushButton(QStringLiteral("Refresh"), m_logsGroup);
    connect(m_refreshLogsBtn, &QPushButton::clicked, this, [this]() {
        if (m_hasCurrentGame) refreshLogs(m_currentGame);
    });

    m_openLogBtn = new QPushButton(QStringLiteral("Open Log"), m_logsGroup);
    connect(m_openLogBtn, &QPushButton::clicked, this, [this]() {
        const QString path = m_logCombo->currentData().toString();
        if (!path.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        }
    });

    m_clearLogsBtn = new QPushButton(QStringLiteral("Clear Logs"), m_logsGroup);
    m_clearLogsBtn->setObjectName(QStringLiteral("dangerButton"));
    connect(m_clearLogsBtn, &QPushButton::clicked, this, [this]() {
        if (!m_hasCurrentGame) return;
        const auto reply = QMessageBox::question(
            this, QStringLiteral("Clear Translation Layer Logs"),
            QStringLiteral("Delete all detected DXVK / VKD3D / Zink log files for %1?")
                .arg(m_currentGame.title));
        if (reply != QMessageBox::Yes) return;
        const OperationResult res = LayerLogInspector::clearLogsForGame(m_currentGame);
        if (!res.warnings.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("Clear Logs"),
                                 res.message + QStringLiteral("\n\n") +
                                     res.warnings.join(QLatin1Char('\n')));
        }
        refreshLogs(m_currentGame);
    });

    logBar->addWidget(m_logCombo, 1);
    logBar->addWidget(m_refreshLogsBtn);
    logBar->addWidget(m_openLogBtn);
    logBar->addWidget(m_clearLogsBtn);
    logsLayout->addLayout(logBar);

    m_logHintsLabel = new QLabel(m_logsGroup);
    m_logHintsLabel->setWordWrap(true);
    m_logHintsLabel->setVisible(false);
    logsLayout->addWidget(m_logHintsLabel);

    m_logViewer = new QPlainTextEdit(m_logsGroup);
    m_logViewer->setReadOnly(true);
    m_logViewer->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_logViewer->setMinimumHeight(130);
    m_logViewer->setMaximumHeight(220);
    m_logViewer->setStyleSheet(QStringLiteral(
        "font-family: Consolas, monospace; font-size: 8.3pt; background-color: #12151e;"));
    m_logViewer->setPlaceholderText(
        QStringLiteral("No DXVK / VKD3D / Zink log files found in this game folder."));
    logsLayout->addWidget(m_logViewer);
    layout->addWidget(m_logsGroup);

    layout->addStretch();
    scroll->setWidget(m_contentWidget);
    outerLayout->addWidget(scroll);

    // Keep pointer to scroll area via parent visibility swap
    m_contentWidget->setProperty("scrollContainer", QVariant::fromValue<QWidget*>(scroll));
}

void GameDetailsPanel::clear() {
    m_currentGameId.clear();
    m_hasCurrentGame = false;
    m_currentGame = GameEntry{};
    m_currentUserEnv.clear();
    m_placeholderLabel->setVisible(true);
    if (auto* scroll = m_contentWidget->property("scrollContainer").value<QWidget*>()) {
        scroll->setVisible(false);
    }
}

void GameDetailsPanel::setGame(const GameEntry* game, const QMap<QString, QString>& userEnvVars) {
    if (!game) {
        clear();
        return;
    }

    m_currentGameId = game->id;
    m_currentGame = *game;
    m_currentUserEnv = userEnvVars;
    m_hasCurrentGame = true;
    m_placeholderLabel->setVisible(false);
    if (auto* scroll = m_contentWidget->property("scrollContainer").value<QWidget*>()) {
        scroll->setVisible(true);
    }

    m_titleLabel->setText(game->title);
    QString sourceText = gameSourceToString(game->source);
    if (!game->steamAppId.isEmpty()) {
        sourceText += QStringLiteral(" (AppID %1)").arg(game->steamAppId);
    }
    m_sourceAndPathLabel->setText(QStringLiteral("%1  •  %2").arg(sourceText, game->installDir));

    updateAntiCheatBanner(*game);
    updateExecutableDetails(*game);
    updateCompatibilityBox(*game);
    updateInstalledBox(*game);
    updateLaunchEnvBox(*game);
    refreshLogs(*game);
}

void GameDetailsPanel::updateAntiCheatBanner(const GameEntry& game) {
    if (game.isAntiCheatBlocked()) {
        QStringList details;
        if (game.hasCompatibilityEntry && !game.compatibility.antiCheat.type.isEmpty()) {
            details << QStringLiteral("Database: %1 — %2")
                           .arg(game.compatibility.antiCheat.type,
                                game.compatibility.antiCheat.details);
        }
        for (const AntiCheatFinding& f : game.antiCheatFindings) {
            details << QStringLiteral("Detected %1 (%2)").arg(f.antiCheatName, f.matchedPath);
        }
        m_bannerLabel->setText(
            QStringLiteral("<b>ANTI-CHEAT WARNING — DO NOT USE ONLINE:</b><br>%1")
                .arg(details.join(QStringLiteral("<br>"))));
        m_bannerLabel->setStyleSheet(QStringLiteral(
            "background-color: #4a161b; border: 1px solid #d93636; border-radius: 6px; "
            "padding: 8px 10px; color: #ffd7d7;"));
        m_bannerLabel->setVisible(true);
    } else if (game.hasAntiCheatWarning()) {
        m_bannerLabel->setText(
            QStringLiteral("<b>Caution:</b> Possible anti-cheat component detected. Verify "
                           "offline/single-player safety before installing custom DLLs."));
        m_bannerLabel->setStyleSheet(QStringLiteral(
            "background-color: #4a3512; border: 1px solid #f59e0b; border-radius: 6px; "
            "padding: 8px 10px; color: #fde68a;"));
        m_bannerLabel->setVisible(true);
    } else if (game.hasCompatibilityEntry &&
               game.compatibility.status == CompatibilityStatus::Verified) {
        m_bannerLabel->setText(
            QStringLiteral("<b>Verified Compatible:</b> Known working with Vulkan translation layers."));
        m_bannerLabel->setStyleSheet(QStringLiteral(
            "background-color: #143624; border: 1px solid #22c55e; border-radius: 6px; "
            "padding: 8px 10px; color: #bbf7d0;"));
        m_bannerLabel->setVisible(true);
    } else {
        m_bannerLabel->setVisible(false);
    }
}

void GameDetailsPanel::updateExecutableDetails(const GameEntry& game) {
    m_updatingExeCombo = true;
    m_exeCombo->clear();
    int selectedIdx = 0;
    for (int i = 0; i < game.executables.size(); ++i) {
        const ExecutableInfo& info = game.executables[i];
        QString label = QStringLiteral("%1 (%2)").arg(info.fileName,
                                                      architectureToString(info.architecture));
        m_exeCombo->addItem(label, info.absolutePath);
        if (info.absolutePath.compare(game.selectedExecutable, Qt::CaseInsensitive) == 0) {
            selectedIdx = i;
        }
    }
    if (!game.executables.isEmpty()) {
        m_exeCombo->setCurrentIndex(selectedIdx);
    }
    m_updatingExeCombo = false;

    const ExecutableInfo* exe = game.currentExecutable();
    if (!exe) {
        m_archLabel->setText(QStringLiteral("No executable found"));
        m_apisLabel->setText(QStringLiteral("Unknown"));
        m_dllsLabel->setText(QStringLiteral("—"));
        return;
    }

    m_archLabel->setText(architectureToString(exe->architecture));
    if (exe->detectedApis.isEmpty()) {
        m_apisLabel->setText(QStringLiteral("None detected (may load dynamically)"));
    } else {
        QStringList apiNames;
        for (GraphicsApi api : exe->detectedApis) {
            apiNames << graphicsApiToString(api);
        }
        m_apisLabel->setText(apiNames.join(QStringLiteral(", ")));
    }
    m_dllsLabel->setText(exe->importedGraphicsDlls.isEmpty()
                             ? QStringLiteral("—")
                             : exe->importedGraphicsDlls.join(QStringLiteral(", ")));
}

void GameDetailsPanel::updateCompatibilityBox(const GameEntry& game) {
    if (!game.hasCompatibilityEntry) {
        m_compatStatusLabel->setText(QStringLiteral("Not in database yet (community PRs welcome)"));
        m_compatRecLabel->setText(QStringLiteral("—"));
        m_compatNotesLabel->setText(QStringLiteral("No curated notes available for this title."));
        return;
    }

    const CompatibilityEntry& c = game.compatibility;
    m_compatStatusLabel->setText(compatibilityStatusToString(c.status));
    if (c.hasRecommendedLayer) {
        QString rec = layerTypeToString(c.recommendedLayer);
        if (!c.recommendedApis.isEmpty()) {
            rec += QStringLiteral(" (%1)").arg(c.recommendedApis.join(QStringLiteral(", ")));
        }
        m_compatRecLabel->setText(rec);
    } else {
        m_compatRecLabel->setText(QStringLiteral("None / Not recommended"));
    }
    m_compatNotesLabel->setText(c.notes.isEmpty() ? QStringLiteral("—") : c.notes);
}

void GameDetailsPanel::updateInstalledBox(const GameEntry& game) {
    const ExecutableInfo* exe = game.currentExecutable();
    const QString targetDir =
        (exe && !exe->absolutePath.isEmpty()) ? QFileInfo(exe->absolutePath).absolutePath()
                                              : game.installDir;

    m_cleanDirBtn->setEnabled(exe != nullptr || !game.installDir.isEmpty());
    m_editConfBtn->setEnabled(exe != nullptr);

    // Shader cache status
    const ShaderCacheInfo cacheInfo = LayerInstaller::findShaderCacheFiles(targetDir);
    if (cacheInfo.files.isEmpty()) {
        m_shaderCacheLabel->setText(QStringLiteral("Shader cache: None detected in game folder"));
        m_clearCacheBtn->setEnabled(false);
    } else {
        const double mb = static_cast<double>(cacheInfo.totalBytes) / (1024.0 * 1024.0);
        m_shaderCacheLabel->setText(QStringLiteral("Shader cache: %1 file(s) (%2 MB)")
                                        .arg(cacheInfo.files.size())
                                        .arg(mb, 0, 'f', 2));
        m_clearCacheBtn->setEnabled(true);
    }

    if (!game.hasInstalledLayer) {
        m_integrityLabel->setVisible(false);
        m_repairBtn->setVisible(false);
        if (game.hasUntrackedLayerFiles()) {
            m_installedSummaryLabel->setText(
                QStringLiteral("<span style='color:#fbbf24;'><b>Untracked / External layer "
                               "files detected</b></span> (not tracked in Vulkanizator)."));
            m_installedFilesLabel->setText(
                QStringLiteral("Found DLL(s): %1 — Use \"Clean Directory\" to remove all layer "
                               "files or \"Install Layer\" to replace them.")
                    .arg(game.detectedExternalLayerFiles.join(QStringLiteral(", "))));
        } else {
            m_installedSummaryLabel->setText(QStringLiteral("No translation layer installed."));
            m_installedFilesLabel->clear();
        }
        m_installBtn->setEnabled(exe != nullptr);
        m_updateBtn->setEnabled(false);
        m_uninstallBtn->setEnabled(false);
        return;
    }

    const InstalledLayerState& s = game.installedLayer;
    QString summary = QStringLiteral("<b>%1 %2</b> (%3)")
                          .arg(layerTypeToString(s.layer), s.version,
                               architectureToString(s.architecture));
    if (!game.availableUpdateVersion.isEmpty()) {
        summary += QStringLiteral("  <span style='color:#60a5fa;'><b>• Update available: %1</b></span>")
                       .arg(game.availableUpdateVersion.toHtmlEscaped());
    }
    if (s.hasPairedDxvk) {
        summary += QStringLiteral("<br>Paired dxgi.dll: %1 %2")
                       .arg(layerTypeToString(s.pairedDxvkLayer), s.pairedDxvkVersion);
    }
    m_installedSummaryLabel->setText(summary);

    // SHA-256 integrity banner
    if (game.integrity.needsRepair()) {
        QStringList issues;
        if (!game.integrity.missingFiles.isEmpty()) {
            QStringList names;
            for (const QString& p : game.integrity.missingFiles) {
                names << QFileInfo(p).fileName();
            }
            issues << QStringLiteral("Missing: %1").arg(names.join(QStringLiteral(", ")));
        }
        if (!game.integrity.modifiedFiles.isEmpty()) {
            QStringList names;
            for (const QString& p : game.integrity.modifiedFiles) {
                names << QFileInfo(p).fileName();
            }
            issues << QStringLiteral("Modified: %1").arg(names.join(QStringLiteral(", ")));
        }
        m_integrityLabel->setText(
            QStringLiteral("<b>Integrity Warning (files changed on disk):</b> %1")
                .arg(issues.join(QStringLiteral(" • ")).toHtmlEscaped()));
        m_integrityLabel->setStyleSheet(QStringLiteral(
            "background-color: #4a3512; border: 1px solid #f59e0b; border-radius: 5px; "
            "padding: 6px 8px; color: #fde68a; font-size: 8.6pt;"));
        m_integrityLabel->setVisible(true);
        m_repairBtn->setVisible(true);
    } else {
        m_integrityLabel->setVisible(false);
        m_repairBtn->setVisible(false);
    }

    QStringList names;
    for (auto it = s.installedFiles.constBegin(); it != s.installedFiles.constEnd(); ++it) {
        names << QFileInfo(it.key()).fileName();
    }
    QString filesLine = QStringLiteral("Installed DLLs: %1").arg(names.join(QStringLiteral(", ")));
    if (!s.backupFiles.isEmpty()) {
        filesLine += QStringLiteral("  •  %1 backup(s) preserved").arg(s.backupFiles.size());
    }
    m_installedFilesLabel->setText(filesLine);

    m_installBtn->setEnabled(true);
    m_updateBtn->setEnabled(true);
    m_uninstallBtn->setEnabled(true);
}

void GameDetailsPanel::updateLaunchEnvBox(const GameEntry& game) {
    const ExecutableInfo* exe = game.currentExecutable();
    const bool hasExe = (exe != nullptr && QFileInfo::exists(exe->absolutePath));
    m_launchBtn->setEnabled(hasExe);
    m_testHudBtn->setEnabled(hasExe);

    const bool zinkInstalled =
        game.hasInstalledLayer && game.installedLayer.layer == LayerType::Zink;
    m_launchBtn->setText(zinkInstalled ? QStringLiteral("Launch with Zink")
                                       : QStringLiteral("Launch Game"));

    const QMap<QString, QString> effectiveEnv =
        LayerInstaller::buildLaunchEnvironment(game, m_currentUserEnv, /*enableHud=*/false);
    if (effectiveEnv.isEmpty()) {
        m_envSummaryLabel->setText(
            QStringLiteral("No custom environment variables configured.\n"
                           "Use \"Test with HUD\" to launch with a temporary Vulkan/DXVK/VKD3D "
                           "overlay, or \"Env Vars...\" to configure GPU filter / HUD / VKD3D."));
    } else {
        QStringList lines;
        for (auto it = effectiveEnv.constBegin(); it != effectiveEnv.constEnd(); ++it) {
            lines << QStringLiteral("%1=%2").arg(it.key(), it.value());
        }
        m_envSummaryLabel->setText(lines.join(QLatin1Char('\n')));
    }

    bool hasOpenGl = exe && exe->detectedApis.contains(GraphicsApi::OpenGL);
    if (!hasOpenGl && game.hasCompatibilityEntry) {
        hasOpenGl = game.compatibility.graphicsApis.contains(GraphicsApi::OpenGL);
    }
    if ((hasOpenGl || zinkInstalled) && exe) {
        const QString batPath = QFileInfo(exe->absolutePath).absolutePath() + QLatin1Char('/') +
                                QLatin1String(LayerInstaller::kZinkLauncherScriptName);
        if (QFileInfo::exists(batPath)) {
            m_zinkScriptStatusLabel->setText(
                QStringLiteral("Zink helper script present: %1")
                    .arg(QLatin1String(LayerInstaller::kZinkLauncherScriptName)));
        } else {
            m_zinkScriptStatusLabel->setText(
                QStringLiteral("Zink: requires GALLIUM_DRIVER=zink and "
                               "MESA_LOADER_DRIVER_OVERRIDE=zink."));
        }
        m_zinkScriptStatusLabel->setVisible(true);
    } else {
        m_zinkScriptStatusLabel->setVisible(false);
    }
}

void GameDetailsPanel::refreshLogs(const GameEntry& game) {
    const QVector<LayerLogFile> logs = LayerLogInspector::findLogsForGame(game);
    const QString prevPath = m_logCombo->currentData().toString();

    m_updatingLogCombo = true;
    m_logCombo->clear();
    int selectedIdx = 0;
    for (int i = 0; i < logs.size(); ++i) {
        const LayerLogFile& lf = logs[i];
        const QString label = QStringLiteral("%1 (%2)")
                                  .arg(lf.fileName,
                                       lf.lastModified.toString(QStringLiteral("yyyy-MM-dd hh:mm")));
        m_logCombo->addItem(label, lf.absolutePath);
        if (lf.absolutePath.compare(prevPath, Qt::CaseInsensitive) == 0) {
            selectedIdx = i;
        }
    }
    if (!logs.isEmpty()) {
        m_logCombo->setCurrentIndex(selectedIdx);
    }
    m_updatingLogCombo = false;

    const bool hasLogs = !logs.isEmpty();
    m_logCombo->setEnabled(hasLogs);
    m_openLogBtn->setEnabled(hasLogs);
    m_clearLogsBtn->setEnabled(hasLogs);

    if (!hasLogs) {
        m_logHintsLabel->setVisible(false);
        m_logViewer->clear();
        return;
    }
    displaySelectedLog();
}

void GameDetailsPanel::displaySelectedLog() {
    const QString path = m_logCombo->currentData().toString();
    if (path.isEmpty()) {
        m_logHintsLabel->setVisible(false);
        m_logViewer->clear();
        return;
    }

    const LayerLogAnalysis analysis = LayerLogInspector::inspectLogFile(path);

    if (!analysis.diagnosticHints.isEmpty() || !analysis.errors.isEmpty()) {
        QStringList parts;
        if (!analysis.diagnosticHints.isEmpty()) {
            parts << QStringLiteral("<b>Diagnostic Hints:</b>");
            for (const QString& h : analysis.diagnosticHints) {
                parts << QStringLiteral("• %1").arg(h.toHtmlEscaped());
            }
        }
        if (!analysis.errors.isEmpty()) {
            parts << QStringLiteral("<b>Errors (%1):</b>").arg(analysis.errors.size());
            const int showCount = qMin(5, static_cast<int>(analysis.errors.size()));
            for (int i = 0; i < showCount; ++i) {
                parts << QStringLiteral("<code>%1</code>").arg(analysis.errors[i].toHtmlEscaped());
            }
        }
        m_logHintsLabel->setText(parts.join(QStringLiteral("<br>")));
        m_logHintsLabel->setStyleSheet(QStringLiteral(
            "background-color: #4a161b; border: 1px solid #d93636; border-radius: 5px; "
            "padding: 6px 8px; color: #ffd7d7; font-size: 8.5pt;"));
        m_logHintsLabel->setVisible(true);
    } else {
        m_logHintsLabel->setVisible(false);
    }

    QString preview = analysis.tailContent;
    if (analysis.truncated) {
        preview.prepend(QStringLiteral("[... showing last 128 KB ...]\n"));
    }
    m_logViewer->setPlainText(preview);
}

} // namespace vkiz
