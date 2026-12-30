#pragma once

/**
 * @file GameEnvDialog.h
 * @brief Per-game environment variable editor with quick GPU/HUD/VKD3D presets and Steam preview.
 */

#include "core/Types.h"
#include "core/VulkanDiagnostics.h"

#include <QDialog>
#include <QMap>
#include <QString>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QTableWidget;

namespace vkiz {

/**
 * @brief Edits custom per-game environment variables (DXVK_HUD, DXVK_FILTER_DEVICE_NAME,
 *        VKD3D_CONFIG, DXVK_ASYNC, and arbitrary entries) and previews Steam launch options.
 */
class GameEnvDialog : public QDialog {
    Q_OBJECT

public:
    GameEnvDialog(const GameEntry& game, const QMap<QString, QString>& currentEnv,
                  const VulkanReport& vulkanReport, QWidget* parent = nullptr);

    /** @brief Return the cleaned map of user-configured environment variables. */
    QMap<QString, QString> envVars() const;

private:
    void buildUi();
    void loadEnv(const QMap<QString, QString>& env);
    void updateSteamPreview();
    void addTableRow(const QString& key = {}, const QString& val = {});

    const GameEntry& m_game;
    VulkanReport m_vulkanReport;
    bool m_updating = false;

    QComboBox* m_gpuFilterCombo = nullptr;
    QComboBox* m_dxvkHudCombo = nullptr;
    QLineEdit* m_vkd3dConfigEdit = nullptr;
    QCheckBox* m_chkDxvkAsync = nullptr;
    QTableWidget* m_extraTable = nullptr;
    QLineEdit* m_steamPreviewEdit = nullptr;
};

} // namespace vkiz
