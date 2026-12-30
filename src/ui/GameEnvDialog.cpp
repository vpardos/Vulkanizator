#include "ui/GameEnvDialog.h"

#include "core/LayerInstaller.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

namespace vkiz {

GameEnvDialog::GameEnvDialog(const GameEntry& game, const QMap<QString, QString>& currentEnv,
                             const VulkanReport& vulkanReport, QWidget* parent)
    : QDialog(parent), m_game(game), m_vulkanReport(vulkanReport) {
    setWindowTitle(QStringLiteral("Environment Variables — %1").arg(game.title));
    resize(600, 500);
    buildUi();
    loadEnv(currentEnv);
    updateSteamPreview();
}

void GameEnvDialog::buildUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    auto* quickGroup = new QGroupBox(QStringLiteral("Quick Translation Layer Presets"), this);
    auto* form = new QFormLayout(quickGroup);

    m_gpuFilterCombo = new QComboBox(quickGroup);
    m_gpuFilterCombo->setEditable(true);
    m_gpuFilterCombo->addItem(QStringLiteral("(Default / Automatic)"), QString());
    for (const VulkanGpuInfo& gpu : m_vulkanReport.gpus) {
        m_gpuFilterCombo->addItem(
            QStringLiteral("%1 (%2)").arg(gpu.name, gpu.deviceType), gpu.name);
    }
    connect(m_gpuFilterCombo, &QComboBox::currentTextChanged, this,
            [this]() { updateSteamPreview(); });
    form->addRow(QStringLiteral("GPU (DXVK_FILTER_DEVICE_NAME):"), m_gpuFilterCombo);

    m_dxvkHudCombo = new QComboBox(quickGroup);
    m_dxvkHudCombo->setEditable(true);
    m_dxvkHudCombo->addItem(QStringLiteral("(Unset)"), QString());
    m_dxvkHudCombo->addItem(QStringLiteral("fps"), QStringLiteral("fps"));
    m_dxvkHudCombo->addItem(QStringLiteral("fps,api,devinfo"), QStringLiteral("fps,api,devinfo"));
    m_dxvkHudCombo->addItem(QStringLiteral("fps,frametimes,api,gpuload,memory"),
                            QStringLiteral("fps,frametimes,api,gpuload,memory"));
    m_dxvkHudCombo->addItem(QStringLiteral("full"), QStringLiteral("full"));
    connect(m_dxvkHudCombo, &QComboBox::currentTextChanged, this,
            [this]() { updateSteamPreview(); });
    form->addRow(QStringLiteral("DXVK_HUD:"), m_dxvkHudCombo);

    m_vkd3dConfigEdit = new QLineEdit(quickGroup);
    m_vkd3dConfigEdit->setPlaceholderText(
        QStringLiteral("Optional e.g. dxr,force_static_cbv,no_upload_hvv"));
    connect(m_vkd3dConfigEdit, &QLineEdit::textChanged, this, [this]() { updateSteamPreview(); });
    form->addRow(QStringLiteral("VKD3D_CONFIG:"), m_vkd3dConfigEdit);

    m_chkDxvkAsync = new QCheckBox(QStringLiteral("Set DXVK_ASYNC=1 (legacy async / Sarek)"),
                                   quickGroup);
    connect(m_chkDxvkAsync, &QCheckBox::toggled, this, [this]() { updateSteamPreview(); });
    form->addRow(QString(), m_chkDxvkAsync);
    layout->addWidget(quickGroup);

    // Extra custom env vars table
    auto* extraGroup = new QGroupBox(QStringLiteral("Additional Custom Variables"), this);
    auto* extraLayout = new QVBoxLayout(extraGroup);

    m_extraTable = new QTableWidget(0, 2, extraGroup);
    m_extraTable->setHorizontalHeaderLabels({QStringLiteral("Variable"), QStringLiteral("Value")});
    m_extraTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_extraTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_extraTable->setColumnWidth(0, 220);
    connect(m_extraTable, &QTableWidget::cellChanged, this, [this](int, int) {
        if (!m_updating) updateSteamPreview();
    });
    extraLayout->addWidget(m_extraTable);

    auto* tableBtnRow = new QHBoxLayout();
    auto* addBtn = new QPushButton(QStringLiteral("Add Variable"), extraGroup);
    auto* removeBtn = new QPushButton(QStringLiteral("Remove Selected"), extraGroup);
    connect(addBtn, &QPushButton::clicked, this, [this]() {
        addTableRow();
        m_extraTable->editItem(m_extraTable->item(m_extraTable->rowCount() - 1, 0));
    });
    connect(removeBtn, &QPushButton::clicked, this, [this]() {
        const int row = m_extraTable->currentRow();
        if (row >= 0) {
            m_extraTable->removeRow(row);
            updateSteamPreview();
        }
    });
    tableBtnRow->addWidget(addBtn);
    tableBtnRow->addWidget(removeBtn);
    tableBtnRow->addStretch();
    extraLayout->addLayout(tableBtnRow);
    layout->addWidget(extraGroup, 1);

    // Steam Launch Options live preview
    auto* previewGroup = new QGroupBox(QStringLiteral("Effective Steam Launch Options"), this);
    auto* previewRow = new QHBoxLayout(previewGroup);
    m_steamPreviewEdit = new QLineEdit(previewGroup);
    m_steamPreviewEdit->setReadOnly(true);
    m_steamPreviewEdit->setStyleSheet(QStringLiteral("font-family: Consolas, monospace;"));
    m_steamPreviewEdit->setPlaceholderText(QStringLiteral("(No environment variables set)"));
    auto* copyBtn = new QPushButton(QStringLiteral("Copy"), previewGroup);
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        if (!m_steamPreviewEdit->text().isEmpty()) {
            QApplication::clipboard()->setText(m_steamPreviewEdit->text());
        }
    });
    previewRow->addWidget(m_steamPreviewEdit, 1);
    previewRow->addWidget(copyBtn);
    layout->addWidget(previewGroup);

    auto* buttons =
        new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    if (auto* saveBtn = buttons->button(QDialogButtonBox::Save)) {
        saveBtn->setObjectName(QStringLiteral("primaryButton"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void GameEnvDialog::addTableRow(const QString& key, const QString& val) {
    m_updating = true;
    const int row = m_extraTable->rowCount();
    m_extraTable->insertRow(row);
    m_extraTable->setItem(row, 0, new QTableWidgetItem(key));
    m_extraTable->setItem(row, 1, new QTableWidgetItem(val));
    m_updating = false;
}

void GameEnvDialog::loadEnv(const QMap<QString, QString>& env) {
    m_updating = true;
    const QSet<QString> managed = {
        QStringLiteral("DXVK_FILTER_DEVICE_NAME"),
        QStringLiteral("DXVK_HUD"),
        QStringLiteral("VKD3D_CONFIG"),
        QStringLiteral("DXVK_ASYNC"),
    };

    const QString gpuVal = env.value(QStringLiteral("DXVK_FILTER_DEVICE_NAME"));
    if (!gpuVal.isEmpty()) {
        const int idx = m_gpuFilterCombo->findData(gpuVal);
        if (idx >= 0) {
            m_gpuFilterCombo->setCurrentIndex(idx);
        } else {
            m_gpuFilterCombo->setEditText(gpuVal);
        }
    }

    const QString hudVal = env.value(QStringLiteral("DXVK_HUD"));
    if (!hudVal.isEmpty()) {
        const int idx = m_dxvkHudCombo->findData(hudVal);
        if (idx >= 0) {
            m_dxvkHudCombo->setCurrentIndex(idx);
        } else {
            m_dxvkHudCombo->setEditText(hudVal);
        }
    }

    m_vkd3dConfigEdit->setText(env.value(QStringLiteral("VKD3D_CONFIG")));
    m_chkDxvkAsync->setChecked(env.value(QStringLiteral("DXVK_ASYNC")) == QStringLiteral("1"));

    for (auto it = env.constBegin(); it != env.constEnd(); ++it) {
        if (!managed.contains(it.key())) {
            addTableRow(it.key(), it.value());
        }
    }
    m_updating = false;
}

QMap<QString, QString> GameEnvDialog::envVars() const {
    QMap<QString, QString> out;

    // GPU filter
    const int gpuIdx = m_gpuFilterCombo->currentIndex();
    QString gpuVal;
    if (gpuIdx >= 0 && m_gpuFilterCombo->currentText() == m_gpuFilterCombo->itemText(gpuIdx)) {
        gpuVal = m_gpuFilterCombo->itemData(gpuIdx).toString();
    } else {
        gpuVal = m_gpuFilterCombo->currentText().trimmed();
    }
    if (!gpuVal.isEmpty() && gpuVal != QStringLiteral("(Default / Automatic)")) {
        out.insert(QStringLiteral("DXVK_FILTER_DEVICE_NAME"), gpuVal);
    }

    // DXVK_HUD
    const int hudIdx = m_dxvkHudCombo->currentIndex();
    QString hudVal;
    if (hudIdx >= 0 && m_dxvkHudCombo->currentText() == m_dxvkHudCombo->itemText(hudIdx)) {
        hudVal = m_dxvkHudCombo->itemData(hudIdx).toString();
    } else {
        hudVal = m_dxvkHudCombo->currentText().trimmed();
    }
    if (!hudVal.isEmpty() && hudVal != QStringLiteral("(Unset)")) {
        out.insert(QStringLiteral("DXVK_HUD"), hudVal);
    }

    const QString vkd3d = m_vkd3dConfigEdit->text().trimmed();
    if (!vkd3d.isEmpty()) {
        out.insert(QStringLiteral("VKD3D_CONFIG"), vkd3d);
    }

    if (m_chkDxvkAsync->isChecked()) {
        out.insert(QStringLiteral("DXVK_ASYNC"), QStringLiteral("1"));
    }

    for (int row = 0; row < m_extraTable->rowCount(); ++row) {
        const auto* kItem = m_extraTable->item(row, 0);
        const auto* vItem = m_extraTable->item(row, 1);
        if (!kItem) continue;
        const QString key = kItem->text().trimmed();
        const QString val = vItem ? vItem->text().trimmed() : QString();
        if (!key.isEmpty()) {
            out.insert(key, val);
        }
    }
    return out;
}

void GameEnvDialog::updateSteamPreview() {
    if (m_updating) return;
    const QMap<QString, QString> effective =
        LayerInstaller::buildLaunchEnvironment(m_game, envVars(), /*enableHud=*/false);
    m_steamPreviewEdit->setText(LayerInstaller::buildSteamLaunchOptions(effective));
}

} // namespace vkiz
