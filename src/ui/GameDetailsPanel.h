#pragma once

/**
 * @file GameDetailsPanel.h
 * @brief Right-hand inspector panel displaying details and actions for the selected game.
 */

#include "core/Types.h"

#include <QMap>
#include <QString>
#include <QWidget>

class QComboBox;
class QGroupBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace vkiz {

/**
 * @brief Displays metadata, compatibility status, anti-cheat warnings, and layer actions
 *        for the currently selected GameEntry.
 */
class GameDetailsPanel : public QWidget {
    Q_OBJECT

public:
    explicit GameDetailsPanel(QWidget* parent = nullptr);

    /** @brief Display the specified game entry (or clear the panel when nullptr). */
    void setGame(const GameEntry* game, const QMap<QString, QString>& userEnvVars = {});

    /** @brief Clear the panel to its empty state. */
    void clear();

signals:
    /** @brief Emitted when the user picks a different candidate executable for the game. */
    void executableSelectionChanged(const QString& gameId, const QString& executablePath);

    /** @brief Emitted when the user clicks Install Layer. */
    void installRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Update Layer. */
    void updateRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Repair Layer. */
    void repairRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Uninstall Layer. */
    void uninstallRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Clean Directory. */
    void cleanDirectoryRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Edit dxvk.conf. */
    void editDxvkConfRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Clear Shader Cache. */
    void clearShaderCacheRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Launch Game or Test with HUD. */
    void launchGameRequested(const QString& gameId, bool withHud);

    /** @brief Emitted when the user clicks Edit Env Vars. */
    void editEnvVarsRequested(const QString& gameId);

    /** @brief Emitted when the user clicks Open Game Folder. */
    void openFolderRequested(const QString& gameId);

private:
    void buildUi();
    void updateExecutableDetails(const GameEntry& game);
    void updateAntiCheatBanner(const GameEntry& game);
    void updateCompatibilityBox(const GameEntry& game);
    void updateInstalledBox(const GameEntry& game);
    void updateLaunchEnvBox(const GameEntry& game);
    void refreshLogs(const GameEntry& game);
    void displaySelectedLog();

    QString m_currentGameId;
    GameEntry m_currentGame;
    QMap<QString, QString> m_currentUserEnv;
    bool m_hasCurrentGame = false;
    bool m_updatingExeCombo = false;
    bool m_updatingLogCombo = false;

    QLabel* m_placeholderLabel = nullptr;
    QWidget* m_contentWidget = nullptr;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_sourceAndPathLabel = nullptr;
    QLabel* m_bannerLabel = nullptr;

    QComboBox* m_exeCombo = nullptr;
    QLabel* m_archLabel = nullptr;
    QLabel* m_apisLabel = nullptr;
    QLabel* m_dllsLabel = nullptr;

    QGroupBox* m_compatGroup = nullptr;
    QLabel* m_compatStatusLabel = nullptr;
    QLabel* m_compatRecLabel = nullptr;
    QLabel* m_compatNotesLabel = nullptr;

    QGroupBox* m_installedGroup = nullptr;
    QLabel* m_installedSummaryLabel = nullptr;
    QLabel* m_integrityLabel = nullptr;
    QLabel* m_installedFilesLabel = nullptr;
    QLabel* m_shaderCacheLabel = nullptr;
    QPushButton* m_installBtn = nullptr;
    QPushButton* m_updateBtn = nullptr;
    QPushButton* m_repairBtn = nullptr;
    QPushButton* m_uninstallBtn = nullptr;
    QPushButton* m_editConfBtn = nullptr;
    QPushButton* m_clearCacheBtn = nullptr;
    QPushButton* m_cleanDirBtn = nullptr;
    QPushButton* m_openFolderBtn = nullptr;

    QGroupBox* m_launchGroup = nullptr;
    QLabel* m_envSummaryLabel = nullptr;
    QLabel* m_zinkScriptStatusLabel = nullptr;
    QPushButton* m_launchBtn = nullptr;
    QPushButton* m_testHudBtn = nullptr;
    QPushButton* m_editEnvBtn = nullptr;
    QPushButton* m_copySteamOptsBtn = nullptr;

    QGroupBox* m_logsGroup = nullptr;
    QComboBox* m_logCombo = nullptr;
    QPushButton* m_refreshLogsBtn = nullptr;
    QPushButton* m_openLogBtn = nullptr;
    QPushButton* m_clearLogsBtn = nullptr;
    QLabel* m_logHintsLabel = nullptr;
    QPlainTextEdit* m_logViewer = nullptr;
};

} // namespace vkiz
