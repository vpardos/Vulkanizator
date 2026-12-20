#include "ui/SettingsDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace vkiz {

SettingsDialog::SettingsDialog(const AppSettings& currentSettings, QWidget* parent)
    : QDialog(parent), m_originalSettings(currentSettings) {
    setWindowTitle(QStringLiteral("Vulkanizator Settings"));
    resize(560, 400);
    buildUi(currentSettings);
}

void SettingsDialog::buildUi(const AppSettings& currentSettings) {
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    // Custom scan directories
    auto* scanGroup = new QGroupBox(QStringLiteral("Custom Game Scan Folders"), this);
    auto* scanLayout = new QVBoxLayout(scanGroup);
    m_scanDirsList = new QListWidget(scanGroup);
    m_scanDirsList->addItems(currentSettings.customScanDirs);
    scanLayout->addWidget(m_scanDirsList);

    auto* scanBtnRow = new QHBoxLayout();
    auto* addDirBtn = new QPushButton(QStringLiteral("Add Folder..."), scanGroup);
    auto* removeDirBtn = new QPushButton(QStringLiteral("Remove Selected"), scanGroup);
    connect(addDirBtn, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Select Game Library Folder"));
        if (!dir.isEmpty()) {
            m_scanDirsList->addItem(dir);
        }
    });
    connect(removeDirBtn, &QPushButton::clicked, this, [this]() {
        delete m_scanDirsList->takeItem(m_scanDirsList->currentRow());
    });
    scanBtnRow->addWidget(addDirBtn);
    scanBtnRow->addWidget(removeDirBtn);
    scanBtnRow->addStretch();
    scanLayout->addLayout(scanBtnRow);
    layout->addWidget(scanGroup);

    // Paths & DB Sync
    auto* genGroup = new QGroupBox(QStringLiteral("Storage & Appearance"), this);
    auto* form = new QFormLayout(genGroup);

    auto* cacheRow = new QHBoxLayout();
    m_cacheDirEdit = new QLineEdit(currentSettings.cacheDir, genGroup);
    auto* browseCacheBtn = new QPushButton(QStringLiteral("Browse..."), genGroup);
    connect(browseCacheBtn, &QPushButton::clicked, this, [this]() {
        const QString dir =
            QFileDialog::getExistingDirectory(this, QStringLiteral("Select Cache Directory"));
        if (!dir.isEmpty()) {
            m_cacheDirEdit->setText(dir);
        }
    });
    cacheRow->addWidget(m_cacheDirEdit);
    cacheRow->addWidget(browseCacheBtn);
    form->addRow(QStringLiteral("Layer Cache Dir:"), cacheRow);

    auto* syncRow = new QHBoxLayout();
    m_dbSyncUrlEdit = new QLineEdit(currentSettings.dbSyncUrl, genGroup);
    auto* syncNowBtn = new QPushButton(QStringLiteral("Sync Now"), genGroup);
    connect(syncNowBtn, &QPushButton::clicked, this,
            [this]() { emit syncDatabaseRequested(m_dbSyncUrlEdit->text().trimmed()); });
    syncRow->addWidget(m_dbSyncUrlEdit);
    syncRow->addWidget(syncNowBtn);
    form->addRow(QStringLiteral("DB Sync URL:"), syncRow);

    m_themeCombo = new QComboBox(genGroup);
    m_themeCombo->addItem(QStringLiteral("Dark Theme"), QStringLiteral("dark"));
    m_themeCombo->addItem(QStringLiteral("System Default"), QStringLiteral("system"));
    const int themeIdx = m_themeCombo->findData(currentSettings.theme);
    if (themeIdx >= 0) m_themeCombo->setCurrentIndex(themeIdx);
    form->addRow(QStringLiteral("Theme (restart):"), m_themeCombo);

    layout->addWidget(genGroup);

    auto* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

AppSettings SettingsDialog::settings() const {
    AppSettings s = m_originalSettings;
    s.customScanDirs.clear();
    for (int i = 0; i < m_scanDirsList->count(); ++i) {
        s.customScanDirs.append(m_scanDirsList->item(i)->text());
    }
    s.cacheDir = m_cacheDirEdit->text().trimmed();
    s.dbSyncUrl = m_dbSyncUrlEdit->text().trimmed();
    s.theme = m_themeCombo->currentData().toString();
    return s;
}

} // namespace vkiz
