#pragma once

/**
 * @file InstallLayerDialog.h
 * @brief Modal dialog to configure and confirm installing or updating a translation layer.
 */

#include "core/ReleaseManager.h"
#include "core/Types.h"
#include "core/VulkanDiagnostics.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

namespace vkiz {

/**
 * @brief Configures layer type, version, paired DXVK (for VKD3D-Proton), dxvk.conf options,
 *        Zink helper script generation, and explicit anti-cheat override acknowledgement.
 */
class InstallLayerDialog : public QDialog {
    Q_OBJECT

public:
    InstallLayerDialog(const GameEntry& game, ReleaseManager& releaseManager,
                       const VulkanReport& vulkanReport, bool isUpdateMode,
                       QWidget* parent = nullptr);

    /** @brief Return the validated InstallOptions chosen by the user. */
    InstallOptions selectedOptions() const;

private:
    void buildUi();
    void preselectDefaults();
    void refreshVersionCombos();
    void updateDynamicSections();
    void updatePreflightBanner();
    void updateConfirmEnabled();
    void downloadLatestForSelectedLayer();

    const GameEntry& m_game;
    ReleaseManager& m_releaseManager;
    VulkanReport m_vulkanReport;
    bool m_isUpdateMode = false;
    bool m_isDownloading = false;

    QComboBox* m_layerCombo = nullptr;
    QComboBox* m_versionCombo = nullptr;
    QPushButton* m_fetchDownloadBtn = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_preflightLabel = nullptr;

    QGroupBox* m_dxvkGroup = nullptr;
    QCheckBox* m_chkD3d8 = nullptr;
    QCheckBox* m_chkD3d9 = nullptr;
    QCheckBox* m_chkD3d10And11 = nullptr;
    QCheckBox* m_chkDxgi = nullptr;

    QGroupBox* m_confGroup = nullptr;
    QCheckBox* m_chkWriteConf = nullptr;
    QCheckBox* m_chkPreserveConf = nullptr;
    QCheckBox* m_chkEnableAsync = nullptr;
    QCheckBox* m_chkEnableGpl = nullptr;
    QPlainTextEdit* m_customConfEdit = nullptr;

    QGroupBox* m_vkd3dGroup = nullptr;
    QComboBox* m_pairedDxvkLayerCombo = nullptr;
    QComboBox* m_pairedDxvkVersionCombo = nullptr;

    QGroupBox* m_zinkGroup = nullptr;
    QCheckBox* m_chkCreateZinkBat = nullptr;

    QGroupBox* m_antiCheatGroup = nullptr;
    QCheckBox* m_chkAntiCheatAck = nullptr;

    QPushButton* m_confirmBtn = nullptr;
};

} // namespace vkiz
