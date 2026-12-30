#include "ui/InstallLayerDialog.h"

#include "core/LayerInstaller.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSizePolicy>
#include <QVBoxLayout>

namespace vkiz {

InstallLayerDialog::InstallLayerDialog(const GameEntry& game, ReleaseManager& releaseManager,
                                       const VulkanReport& vulkanReport, bool isUpdateMode,
                                       QWidget* parent)
    : QDialog(parent),
      m_game(game),
      m_releaseManager(releaseManager),
      m_vulkanReport(vulkanReport),
      m_isUpdateMode(isUpdateMode) {
    setWindowTitle(m_isUpdateMode
                       ? QStringLiteral("Update Translation Layer — %1").arg(game.title)
                       : QStringLiteral("Install Translation Layer — %1").arg(game.title));
    setMinimumWidth(540);
    buildUi();
    preselectDefaults();
    refreshVersionCombos();
    updateDynamicSections();
    updateConfirmEnabled();

    connect(&m_releaseManager, &ReleaseManager::releasesFetched, this,
            [this](LayerType layer, const QVector<ReleaseInfo>& releases, const QString& err) {
                if (!m_isDownloading) {
                    return;
                }
                const auto selectedLayer =
                    static_cast<LayerType>(m_layerCombo->currentData().toInt());
                if (layer != selectedLayer) {
                    return;
                }
                if (!err.isEmpty() || releases.isEmpty()) {
                    m_isDownloading = false;
                    m_fetchDownloadBtn->setEnabled(true);
                    m_progressBar->setVisible(false);
                    m_statusLabel->setText(err.isEmpty() ? QStringLiteral("No releases found.")
                                                         : err);
                    return;
                }
                const ReleaseInfo* target = &releases.first();
                if (m_vulkanReport.loaderFound && m_vulkanReport.primaryGpu() != nullptr) {
                    const QString pairedVer =
                        (layer == LayerType::Vkd3dProton) ? m_pairedDxvkVersionCombo->currentText()
                                                          : QString();
                    for (const ReleaseInfo& rel : releases) {
                        if (rel.isPrerelease) continue;
                        if (VulkanDiagnostics::evaluateLayerCompatibility(
                                m_vulkanReport, layer, rel.version, pairedVer)
                                .compatible) {
                            target = &rel;
                            break;
                        }
                    }
                }
                m_statusLabel->setText(
                    QStringLiteral("Downloading %1 %2...")
                        .arg(layerTypeToString(layer), target->version));
                m_releaseManager.downloadAndExtract(*target);
            });

    connect(&m_releaseManager, &ReleaseManager::downloadProgress, this,
            [this](LayerType, const QString&, qint64 received, qint64 total) {
                if (!m_isDownloading) return;
                if (total > 0) {
                    m_progressBar->setRange(0, 100);
                    m_progressBar->setValue(static_cast<int>((received * 100) / total));
                } else {
                    m_progressBar->setRange(0, 0);
                }
            });

    connect(&m_releaseManager, &ReleaseManager::downloadFinished, this,
            [this](LayerType layer, const QString& version, bool success, const QString& message) {
                if (!m_isDownloading) return;
                m_isDownloading = false;
                m_fetchDownloadBtn->setEnabled(true);
                m_progressBar->setVisible(false);
                m_statusLabel->setText(message);
                if (success) {
                    refreshVersionCombos();
                    if (layer == static_cast<LayerType>(m_layerCombo->currentData().toInt())) {
                        const int idx = m_versionCombo->findText(
                            ReleaseManager::sanitizeVersionName(version));
                        if (idx >= 0) m_versionCombo->setCurrentIndex(idx);
                    }
                }
                updateConfirmEnabled();
            });
}

void InstallLayerDialog::buildUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    // Layer & version picker
    auto* form = new QFormLayout();
    m_layerCombo = new QComboBox(this);
    m_layerCombo->addItem(layerTypeToString(LayerType::Dxvk), static_cast<int>(LayerType::Dxvk));
    m_layerCombo->addItem(layerTypeToString(LayerType::DxvkGplAsync),
                          static_cast<int>(LayerType::DxvkGplAsync));
    m_layerCombo->addItem(layerTypeToString(LayerType::DxvkSarek),
                          static_cast<int>(LayerType::DxvkSarek));
    m_layerCombo->addItem(layerTypeToString(LayerType::Vkd3dProton),
                          static_cast<int>(LayerType::Vkd3dProton));
    m_layerCombo->addItem(layerTypeToString(LayerType::Zink), static_cast<int>(LayerType::Zink));
    connect(m_layerCombo, &QComboBox::currentIndexChanged, this, [this]() {
        refreshVersionCombos();
        updateDynamicSections();
        updateConfirmEnabled();
    });
    form->addRow(QStringLiteral("Translation Layer:"), m_layerCombo);

    auto* verRow = new QHBoxLayout();
    m_versionCombo = new QComboBox(this);
    m_versionCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_versionCombo, &QComboBox::currentIndexChanged, this,
            [this]() { updateConfirmEnabled(); });
    m_fetchDownloadBtn = new QPushButton(QStringLiteral("Download Latest"), this);
    connect(m_fetchDownloadBtn, &QPushButton::clicked, this,
            [this]() { downloadLatestForSelectedLayer(); });
    verRow->addWidget(m_versionCombo);
    verRow->addWidget(m_fetchDownloadBtn);
    form->addRow(QStringLiteral("Cached Version:"), verRow);
    layout->addLayout(form);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setVisible(false);
    layout->addWidget(m_progressBar);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #9aa4bd; font-size: 8.8pt;"));
    layout->addWidget(m_statusLabel);

    m_preflightLabel = new QLabel(this);
    m_preflightLabel->setWordWrap(true);
    m_preflightLabel->setVisible(false);
    layout->addWidget(m_preflightLabel);

    // DXVK / DXVK-gplasync API selection
    m_dxvkGroup = new QGroupBox(QStringLiteral("DirectX DLLs to Install"), this);
    auto* dxvkLayout = new QHBoxLayout(m_dxvkGroup);
    m_chkD3d8 = new QCheckBox(QStringLiteral("d3d8.dll (DX8)"), m_dxvkGroup);
    m_chkD3d9 = new QCheckBox(QStringLiteral("d3d9.dll (DX9)"), m_dxvkGroup);
    m_chkD3d10And11 = new QCheckBox(QStringLiteral("d3d10core + d3d11 (DX10/11)"), m_dxvkGroup);
    m_chkDxgi = new QCheckBox(QStringLiteral("dxgi.dll"), m_dxvkGroup);
    dxvkLayout->addWidget(m_chkD3d8);
    dxvkLayout->addWidget(m_chkD3d9);
    dxvkLayout->addWidget(m_chkD3d10And11);
    dxvkLayout->addWidget(m_chkDxgi);
    layout->addWidget(m_dxvkGroup);

    // VKD3D-Proton pairing (required dxgi.dll from DXVK)
    m_vkd3dGroup =
        new QGroupBox(QStringLiteral("VKD3D-Proton Requirement (DXVK dxgi.dll)"), this);
    auto* vkd3dLayout = new QVBoxLayout(m_vkd3dGroup);
    auto* vkd3dNote = new QLabel(
        QStringLiteral("On Windows, VKD3D-Proton installs <b>d3d12.dll</b> and "
                       "<b>d3d12core.dll</b> and <b>requires dxgi.dll from DXVK</b> "
                       "(matching game architecture)."),
        m_vkd3dGroup);
    vkd3dNote->setWordWrap(true);
    vkd3dLayout->addWidget(vkd3dNote);

    auto* pairForm = new QFormLayout();
    m_pairedDxvkLayerCombo = new QComboBox(m_vkd3dGroup);
    m_pairedDxvkLayerCombo->addItem(layerTypeToString(LayerType::Dxvk),
                                    static_cast<int>(LayerType::Dxvk));
    m_pairedDxvkLayerCombo->addItem(layerTypeToString(LayerType::DxvkGplAsync),
                                    static_cast<int>(LayerType::DxvkGplAsync));
    m_pairedDxvkLayerCombo->addItem(layerTypeToString(LayerType::DxvkSarek),
                                    static_cast<int>(LayerType::DxvkSarek));
    connect(m_pairedDxvkLayerCombo, &QComboBox::currentIndexChanged, this, [this]() {
        refreshVersionCombos();
        updateConfirmEnabled();
    });
    m_pairedDxvkVersionCombo = new QComboBox(m_vkd3dGroup);
    connect(m_pairedDxvkVersionCombo, &QComboBox::currentIndexChanged, this,
            [this]() { updateConfirmEnabled(); });
    pairForm->addRow(QStringLiteral("DXVK Source:"), m_pairedDxvkLayerCombo);
    pairForm->addRow(QStringLiteral("DXVK Version:"), m_pairedDxvkVersionCombo);
    vkd3dLayout->addLayout(pairForm);
    layout->addWidget(m_vkd3dGroup);

    // dxvk.conf options
    m_confGroup = new QGroupBox(QStringLiteral("dxvk.conf Options"), this);
    auto* confLayout = new QVBoxLayout(m_confGroup);
    m_chkWriteConf = new QCheckBox(QStringLiteral("Write dxvk.conf next to game executable"),
                                   m_confGroup);
    m_chkPreserveConf =
        new QCheckBox(QStringLiteral("Preserve existing dxvk.conf if already present"), m_confGroup);
    m_chkPreserveConf->setChecked(true);
    m_chkEnableAsync = new QCheckBox(
        QStringLiteral("dxvk.enableAsync = true (DXVK-gplasync / DXVK-Sarek)"), m_confGroup);
    m_chkEnableGpl =
        new QCheckBox(QStringLiteral("dxvk.enableGraphicsPipelineLibrary = Auto"), m_confGroup);
    m_customConfEdit = new QPlainTextEdit(m_confGroup);
    m_customConfEdit->setPlaceholderText(QStringLiteral("Optional extra dxvk.conf lines..."));
    m_customConfEdit->setFixedHeight(58);
    confLayout->addWidget(m_chkWriteConf);
    confLayout->addWidget(m_chkPreserveConf);
    confLayout->addWidget(m_chkEnableAsync);
    confLayout->addWidget(m_chkEnableGpl);
    confLayout->addWidget(m_customConfEdit);
    layout->addWidget(m_confGroup);

    // Zink options
    m_zinkGroup = new QGroupBox(QStringLiteral("Zink (Mesa3D) Launch Setup"), this);
    auto* zinkLayout = new QVBoxLayout(m_zinkGroup);
    m_chkCreateZinkBat = new QCheckBox(
        QStringLiteral("Generate launch_vulkanizator_zink.bat next to the game executable"),
        m_zinkGroup);
    m_chkCreateZinkBat->setChecked(true);
    auto* zinkHint = new QLabel(
        QStringLiteral("Steam launch option:<br><code>%1</code>")
            .arg(LayerInstaller::buildSteamZinkLaunchOptions().toHtmlEscaped()),
        m_zinkGroup);
    zinkHint->setWordWrap(true);
    zinkHint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    zinkLayout->addWidget(m_chkCreateZinkBat);
    zinkLayout->addWidget(zinkHint);
    layout->addWidget(m_zinkGroup);

    // Anti-cheat explicit safety gate
    m_antiCheatGroup = new QGroupBox(QStringLiteral("Anti-Cheat Safety Gate"), this);
    m_antiCheatGroup->setStyleSheet(
        QStringLiteral("QGroupBox { border-color: #d93636; background: #361418; }"));
    auto* acLayout = new QVBoxLayout(m_antiCheatGroup);
    auto* acWarn = new QLabel(
        QStringLiteral("This game is flagged for anti-cheat protection. Installing custom "
                       "graphics DLLs can trigger account bans or prevent launching online. "
                       "Only proceed for strictly offline testing at your own risk."),
        m_antiCheatGroup);
    acWarn->setWordWrap(true);
    m_chkAntiCheatAck = new QCheckBox(
        QStringLiteral("I understand the anti-cheat risk and want to override this safeguard"),
        m_antiCheatGroup);
    connect(m_chkAntiCheatAck, &QCheckBox::toggled, this, [this]() { updateConfirmEnabled(); });
    acLayout->addWidget(acWarn);
    acLayout->addWidget(m_chkAntiCheatAck);
    m_antiCheatGroup->setVisible(m_game.isAntiCheatBlocked());
    layout->addWidget(m_antiCheatGroup);

    // Dialog buttons
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_confirmBtn =
        buttons->addButton(m_isUpdateMode ? QStringLiteral("Update Layer")
                                          : QStringLiteral("Install Layer"),
                           QDialogButtonBox::AcceptRole);
    m_confirmBtn->setObjectName(QStringLiteral("primaryButton"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void InstallLayerDialog::preselectDefaults() {
    LayerType preferred = LayerType::Dxvk;
    if (m_isUpdateMode && m_game.hasInstalledLayer) {
        preferred = m_game.installedLayer.layer;
    } else if (m_game.hasCompatibilityEntry && m_game.compatibility.hasRecommendedLayer) {
        preferred = m_game.compatibility.recommendedLayer;
    } else if (const ExecutableInfo* exe = m_game.currentExecutable()) {
        if (exe->detectedApis.contains(GraphicsApi::DirectX12)) {
            preferred = LayerType::Vkd3dProton;
        } else if (exe->detectedApis.contains(GraphicsApi::OpenGL) &&
                   !exe->detectedApis.contains(GraphicsApi::DirectX9) &&
                   !exe->detectedApis.contains(GraphicsApi::DirectX11)) {
            preferred = LayerType::Zink;
        } else if (const VulkanGpuInfo* gpu = m_vulkanReport.primaryGpu();
                   gpu && (gpu->apiMajor < 1 || (gpu->apiMajor == 1 && gpu->apiMinor < 3))) {
            // Recommend DXVK-Sarek automatically on Vulkan 1.1/1.2 GPUs
            preferred = LayerType::DxvkSarek;
        }
    }

    const int layerIdx = m_layerCombo->findData(static_cast<int>(preferred));
    if (layerIdx >= 0) {
        m_layerCombo->setCurrentIndex(layerIdx);
    }

    // Default DXVK API checkboxes based on detected APIs
    if (const ExecutableInfo* exe = m_game.currentExecutable()) {
        m_chkD3d8->setChecked(exe->detectedApis.contains(GraphicsApi::DirectX8));
        m_chkD3d9->setChecked(exe->detectedApis.contains(GraphicsApi::DirectX9) ||
                              exe->detectedApis.isEmpty());
        const bool dx1011 = exe->detectedApis.contains(GraphicsApi::DirectX10) ||
                            exe->detectedApis.contains(GraphicsApi::DirectX11) ||
                            exe->detectedApis.isEmpty();
        m_chkD3d10And11->setChecked(dx1011);
        m_chkDxgi->setChecked(dx1011);
    } else {
        m_chkD3d9->setChecked(true);
        m_chkD3d10And11->setChecked(true);
        m_chkDxgi->setChecked(true);
    }

    // Apply DB dxvkConf presets if available
    if (m_game.hasCompatibilityEntry && !m_game.compatibility.dxvkConf.isEmpty()) {
        m_chkWriteConf->setChecked(true);
        QStringList extraLines;
        for (auto it = m_game.compatibility.dxvkConf.constBegin();
             it != m_game.compatibility.dxvkConf.constEnd(); ++it) {
            if (it.key() == QStringLiteral("dxvk.enableAsync")) {
                m_chkEnableAsync->setChecked(it.value().compare(QStringLiteral("true"),
                                                                Qt::CaseInsensitive) == 0);
            } else {
                extraLines << QStringLiteral("%1 = %2").arg(it.key(), it.value());
            }
        }
        m_customConfEdit->setPlainText(extraLines.join(QLatin1Char('\n')));
    }
}

void InstallLayerDialog::refreshVersionCombos() {
    const auto layer = static_cast<LayerType>(m_layerCombo->currentData().toInt());
    const QString prevVer = m_versionCombo->currentText();
    m_versionCombo->clear();
    const QStringList versions = m_releaseManager.cachedVersions(layer);
    m_versionCombo->addItems(versions);
    const int restoreIdx = m_versionCombo->findText(prevVer);
    if (restoreIdx >= 0) {
        m_versionCombo->setCurrentIndex(restoreIdx);
    }

    const auto pairedLayer =
        static_cast<LayerType>(m_pairedDxvkLayerCombo->currentData().toInt());
    const QString prevPaired = m_pairedDxvkVersionCombo->currentText();
    m_pairedDxvkVersionCombo->clear();
    m_pairedDxvkVersionCombo->addItems(m_releaseManager.cachedVersions(pairedLayer));
    const int restorePaired = m_pairedDxvkVersionCombo->findText(prevPaired);
    if (restorePaired >= 0) {
        m_pairedDxvkVersionCombo->setCurrentIndex(restorePaired);
    }
}

void InstallLayerDialog::updateDynamicSections() {
    const auto layer = static_cast<LayerType>(m_layerCombo->currentData().toInt());
    const bool isDxvk = (layer == LayerType::Dxvk || layer == LayerType::DxvkGplAsync ||
                         layer == LayerType::DxvkSarek);
    const bool isVkd3d = (layer == LayerType::Vkd3dProton);
    const bool isZink = (layer == LayerType::Zink);

    m_dxvkGroup->setVisible(isDxvk);
    m_vkd3dGroup->setVisible(isVkd3d);
    m_confGroup->setVisible(isDxvk || isVkd3d);
    m_zinkGroup->setVisible(isZink);
    m_chkEnableAsync->setEnabled(layer == LayerType::DxvkGplAsync ||
                                 layer == LayerType::DxvkSarek);
    if (layer == LayerType::DxvkGplAsync && !m_chkWriteConf->isChecked()) {
        m_chkEnableAsync->setChecked(true);
    }
}

void InstallLayerDialog::updatePreflightBanner() {
    const auto layer = static_cast<LayerType>(m_layerCombo->currentData().toInt());
    const QString version = m_versionCombo->currentText();
    const QString pairedVer =
        (layer == LayerType::Vkd3dProton) ? m_pairedDxvkVersionCombo->currentText() : QString();

    if (version.isEmpty() && m_vulkanReport.loaderFound) {
        m_preflightLabel->setVisible(false);
        return;
    }

    const PreflightResult pf = VulkanDiagnostics::evaluateLayerCompatibility(
        m_vulkanReport, layer, version, pairedVer);

    if (pf.severity == QStringLiteral("ok")) {
        m_preflightLabel->setText(QStringLiteral("<b>%1</b>").arg(pf.headline.toHtmlEscaped()));
        m_preflightLabel->setStyleSheet(QStringLiteral(
            "background-color: #143624; border: 1px solid #22c55e; border-radius: 5px; "
            "padding: 6px 8px; color: #bbf7d0; font-size: 8.8pt;"));
        m_preflightLabel->setVisible(true);
        return;
    }

    QStringList lines;
    lines << QStringLiteral("<b>%1</b>").arg(pf.headline.toHtmlEscaped());
    for (const QString& w : pf.warnings) {
        lines << QStringLiteral("• %1").arg(w.toHtmlEscaped());
    }
    for (const QString& r : pf.recommendations) {
        lines << QStringLiteral("<i>Recommendation:</i> %1").arg(r.toHtmlEscaped());
    }
    m_preflightLabel->setText(lines.join(QStringLiteral("<br>")));
    if (pf.severity == QStringLiteral("error")) {
        m_preflightLabel->setStyleSheet(QStringLiteral(
            "background-color: #4a161b; border: 1px solid #d93636; border-radius: 5px; "
            "padding: 6px 8px; color: #ffd7d7; font-size: 8.8pt;"));
    } else {
        m_preflightLabel->setStyleSheet(QStringLiteral(
            "background-color: #4a3512; border: 1px solid #f59e0b; border-radius: 5px; "
            "padding: 6px 8px; color: #fde68a; font-size: 8.8pt;"));
    }
    m_preflightLabel->setVisible(true);
}

void InstallLayerDialog::updateConfirmEnabled() {
    const auto layer = static_cast<LayerType>(m_layerCombo->currentData().toInt());
    bool hasVersion = !m_versionCombo->currentText().isEmpty();
    bool hasPairedOk =
        (layer != LayerType::Vkd3dProton) || !m_pairedDxvkVersionCombo->currentText().isEmpty();
    bool acOk = !m_game.isAntiCheatBlocked() || m_chkAntiCheatAck->isChecked();

    m_confirmBtn->setEnabled(hasVersion && hasPairedOk && acOk && !m_isDownloading);
    if (!hasVersion) {
        m_statusLabel->setText(
            QStringLiteral("No cached version found for %1. Click \"Download Latest\" or open "
                           "Release Manager.")
                .arg(layerTypeToString(layer)));
    } else if (!hasPairedOk) {
        m_statusLabel->setText(QStringLiteral(
            "VKD3D-Proton requires a cached DXVK (or DXVK-gplasync) version to supply dxgi.dll. "
            "Download one via Release Manager first."));
    } else if (!m_isDownloading) {
        m_statusLabel->clear();
    }
    updatePreflightBanner();
}

void InstallLayerDialog::downloadLatestForSelectedLayer() {
    const auto layer = static_cast<LayerType>(m_layerCombo->currentData().toInt());
    m_isDownloading = true;
    m_fetchDownloadBtn->setEnabled(false);
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 0);
    m_statusLabel->setText(
        QStringLiteral("Fetching latest %1 release metadata...").arg(layerTypeToString(layer)));
    updateConfirmEnabled();
    m_releaseManager.fetchReleases(layer);
}

InstallOptions InstallLayerDialog::selectedOptions() const {
    InstallOptions opts;
    opts.layer = static_cast<LayerType>(m_layerCombo->currentData().toInt());
    opts.version = m_versionCombo->currentText();
    opts.layerCacheDir = m_releaseManager.versionCacheDir(opts.layer, opts.version);

    opts.installD3d8 = m_chkD3d8->isChecked();
    opts.installD3d9 = m_chkD3d9->isChecked();
    opts.installD3d10And11 = m_chkD3d10And11->isChecked();
    opts.installDxgi = m_chkDxgi->isChecked();

    opts.writeDxvkConf = m_chkWriteConf->isChecked();
    opts.preserveExistingDxvkConf = m_chkPreserveConf->isChecked();
    opts.enableAsync = m_chkEnableAsync->isChecked();
    opts.enableGpl = m_chkEnableGpl->isChecked();
    opts.customDxvkConfLines = m_customConfEdit->toPlainText();

    if (opts.layer == LayerType::Vkd3dProton) {
        opts.pairedDxvkLayer =
            static_cast<LayerType>(m_pairedDxvkLayerCombo->currentData().toInt());
        opts.pairedDxvkVersion = m_pairedDxvkVersionCombo->currentText();
        opts.pairedDxvkCacheDir =
            m_releaseManager.versionCacheDir(opts.pairedDxvkLayer, opts.pairedDxvkVersion);
    }

    opts.createZinkLauncherScript = m_chkCreateZinkBat->isChecked();
    opts.allowAntiCheatOverride = m_game.isAntiCheatBlocked() && m_chkAntiCheatAck->isChecked();
    return opts;
}

} // namespace vkiz
