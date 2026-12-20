#pragma once

/**
 * @file ReleaseManagerDialog.h
 * @brief Tabbed browser for upstream DXVK, DXVK-gplasync, VKD3D-Proton, and Mesa3D Zink releases.
 */

#include "core/ReleaseManager.h"

#include <QDialog>
#include <QMap>

class QLabel;
class QProgressBar;
class QTabWidget;
class QTableWidget;

namespace vkiz {

/** @brief Lets users fetch, download, extract, and delete cached translation layer releases. */
class ReleaseManagerDialog : public QDialog {
    Q_OBJECT

public:
    explicit ReleaseManagerDialog(ReleaseManager& releaseManager, QWidget* parent = nullptr);

private:
    struct LayerTab {
        LayerType layer;
        QTableWidget* table = nullptr;
        QVector<ReleaseInfo> releases;
    };

    void buildUi();
    QWidget* createLayerTab(LayerType layer);
    void populateCachedOnly(LayerType layer);
    void populateReleases(LayerType layer, const QVector<ReleaseInfo>& releases);

    ReleaseManager& m_releaseManager;
    QTabWidget* m_tabs = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QLabel* m_statusLabel = nullptr;
    QMap<LayerType, LayerTab> m_layerTabs;
};

} // namespace vkiz
