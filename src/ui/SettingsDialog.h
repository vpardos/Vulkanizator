#pragma once

/**
 * @file SettingsDialog.h
 * @brief Application settings dialog (custom scan folders, cache dir, DB sync URL, theme).
 */

#include "core/SettingsStore.h"

#include <QDialog>

class QComboBox;
class QLineEdit;
class QListWidget;

namespace vkiz {

/** @brief Edits AppSettings and optionally triggers an immediate compatibility DB sync. */
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const AppSettings& currentSettings, QWidget* parent = nullptr);

    /** @brief Return updated AppSettings reflecting dialog fields. */
    AppSettings settings() const;

signals:
    /** @brief Emitted when the user clicks Sync Now inside the settings dialog. */
    void syncDatabaseRequested(const QString& url);

private:
    void buildUi(const AppSettings& currentSettings);

    QListWidget* m_scanDirsList = nullptr;
    QLineEdit* m_cacheDirEdit = nullptr;
    QLineEdit* m_dbSyncUrlEdit = nullptr;
    QComboBox* m_themeCombo = nullptr;
    AppSettings m_originalSettings;
};

} // namespace vkiz
