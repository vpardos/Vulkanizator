#pragma once

/**
 * @file DxvkConfigDialog.h
 * @brief Visual editor dialog for per-game dxvk.conf files.
 */

#include "core/DxvkConfig.h"

#include <QDialog>
#include <QMap>
#include <QString>

class QCheckBox;
class QComboBox;
class QPlainTextEdit;
class QSpinBox;

namespace vkiz {

/**
 * @brief Provides structured toggles for common dxvk.conf options (HUD, FPS cap, VSync,
 *        latency, async/GPL) while preserving unknown keys and comments.
 */
class DxvkConfigDialog : public QDialog {
    Q_OBJECT

public:
    /**
     * @brief Construct a visual dxvk.conf editor targeting confFilePath.
     * @param gameTitle Display title of the game shown in the window header.
     * @param confFilePath Absolute path to `<exeDir>/dxvk.conf`.
     * @param parent Optional parent widget.
     */
    DxvkConfigDialog(const QString& gameTitle, const QString& confFilePath,
                     QWidget* parent = nullptr);

private:
    void buildUi();
    void loadFromConfig(const DxvkConfig& cfg);
    DxvkConfig buildConfigFromUi() const;
    void handleResetDefaults();
    void handleSave();

    static QStringList managedKeys();

    QString m_confPath;
    DxvkConfig m_config;

    // HUD controls
    QCheckBox* m_chkEnableHud = nullptr;
    QMap<QString, QCheckBox*> m_hudCheckboxes;
    QComboBox* m_hudScaleCombo = nullptr;

    // Frame rate & sync
    QSpinBox* m_dxvkMaxFpsSpin = nullptr;
    QSpinBox* m_d3d9MaxFpsSpin = nullptr;
    QComboBox* m_syncIntervalCombo = nullptr;
    QComboBox* m_tearFreeCombo = nullptr;

    // Latency & shader compiler
    QSpinBox* m_maxLatencySpin = nullptr;
    QSpinBox* m_compilerThreadsSpin = nullptr;
    QComboBox* m_asyncCombo = nullptr;
    QComboBox* m_gplAsyncCacheCombo = nullptr;
    QComboBox* m_gplCombo = nullptr;

    // Preserved comments & custom entries
    QPlainTextEdit* m_customEdit = nullptr;
};

} // namespace vkiz
