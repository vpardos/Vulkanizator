#include "ui/ReleaseManagerDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace vkiz {

ReleaseManagerDialog::ReleaseManagerDialog(ReleaseManager& releaseManager, QWidget* parent)
    : QDialog(parent), m_releaseManager(releaseManager) {
    setWindowTitle(QStringLiteral("Release & Cache Manager"));
    resize(780, 480);
    buildUi();

    connect(&m_releaseManager, &ReleaseManager::releasesFetched, this,
            [this](LayerType layer, const QVector<ReleaseInfo>& releases, const QString& err) {
                m_progressBar->setVisible(false);
                if (!err.isEmpty()) {
                    m_statusLabel->setText(err);
                    return;
                }
                populateReleases(layer, releases);
                m_statusLabel->setText(
                    QStringLiteral("Loaded %1 release(s) for %2.")
                        .arg(releases.size())
                        .arg(layerTypeToString(layer)));
            });

    connect(&m_releaseManager, &ReleaseManager::downloadProgress, this,
            [this](LayerType layer, const QString& version, qint64 received, qint64 total) {
                m_progressBar->setVisible(true);
                if (total > 0) {
                    m_progressBar->setRange(0, 100);
                    m_progressBar->setValue(static_cast<int>((received * 100) / total));
                } else {
                    m_progressBar->setRange(0, 0);
                }
                m_statusLabel->setText(
                    QStringLiteral("Downloading %1 %2...").arg(layerTypeToString(layer), version));
            });

    connect(&m_releaseManager, &ReleaseManager::downloadFinished, this,
            [this](LayerType layer, const QString&, bool success, const QString& message) {
                m_progressBar->setVisible(false);
                m_statusLabel->setText(message);
                if (success) {
                    auto& tab = m_layerTabs[layer];
                    if (tab.releases.isEmpty()) {
                        populateCachedOnly(layer);
                    } else {
                        const QStringList cached = m_releaseManager.cachedVersions(layer);
                        for (ReleaseInfo& r : tab.releases) {
                            r.isCached = cached.contains(ReleaseManager::sanitizeVersionName(r.version));
                        }
                        populateReleases(layer, tab.releases);
                    }
                }
            });
}

void ReleaseManagerDialog::buildUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    m_tabs = new QTabWidget(this);
    const QVector<LayerType> layers = {
        LayerType::Dxvk,
        LayerType::DxvkGplAsync,
        LayerType::DxvkSarek,
        LayerType::Vkd3dProton,
        LayerType::Zink,
    };
    for (LayerType l : layers) {
        m_tabs->addTab(createLayerTab(l), layerTypeToString(l));
        populateCachedOnly(l);
    }
    layout->addWidget(m_tabs);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setVisible(false);
    layout->addWidget(m_progressBar);

    auto* bottomRow = new QHBoxLayout();
    m_statusLabel =
        new QLabel(QStringLiteral("Cache directory: %1").arg(m_releaseManager.cacheDir()), this);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #9aa4bd; font-size: 8.8pt;"));
    bottomRow->addWidget(m_statusLabel, 1);

    auto* closeBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(closeBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottomRow->addWidget(closeBox);
    layout->addLayout(bottomRow);
}

QWidget* ReleaseManagerDialog::createLayerTab(LayerType layer) {
    auto* page = new QWidget(this);
    auto* vbox = new QVBoxLayout(page);

    auto* toolbar = new QHBoxLayout();
    auto* refreshBtn = new QPushButton(QStringLiteral("Fetch Online Releases"), page);
    auto* downloadBtn = new QPushButton(QStringLiteral("Download Selected"), page);
    downloadBtn->setObjectName(QStringLiteral("primaryButton"));
    auto* deleteBtn = new QPushButton(QStringLiteral("Delete Cached"), page);
    deleteBtn->setObjectName(QStringLiteral("dangerButton"));

    toolbar->addWidget(refreshBtn);
    toolbar->addWidget(downloadBtn);
    toolbar->addWidget(deleteBtn);
    toolbar->addStretch();
    vbox->addLayout(toolbar);

    auto* table = new QTableWidget(0, 4, page);
    table->setHorizontalHeaderLabels(
        {QStringLiteral("Version"), QStringLiteral("Published"), QStringLiteral("Asset"),
         QStringLiteral("Status")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    vbox->addWidget(table);

    LayerTab tab;
    tab.layer = layer;
    tab.table = table;
    m_layerTabs.insert(layer, tab);

    connect(refreshBtn, &QPushButton::clicked, this, [this, layer]() {
        m_progressBar->setVisible(true);
        m_progressBar->setRange(0, 0);
        m_statusLabel->setText(
            QStringLiteral("Fetching %1 releases...").arg(layerTypeToString(layer)));
        m_releaseManager.fetchReleases(layer);
    });

    connect(downloadBtn, &QPushButton::clicked, this, [this, layer]() {
        auto& t = m_layerTabs[layer];
        const int row = t.table->currentRow();
        if (row < 0 || row >= t.releases.size()) {
            QMessageBox::information(
                this, QStringLiteral("Select Release"),
                QStringLiteral("Fetch online releases and select a version to download."));
            return;
        }
        m_releaseManager.downloadAndExtract(t.releases[row]);
    });

    connect(deleteBtn, &QPushButton::clicked, this, [this, layer]() {
        auto& t = m_layerTabs[layer];
        const int row = t.table->currentRow();
        if (row < 0) return;
        const QString version = t.table->item(row, 0)->text();
        const OperationResult res = m_releaseManager.removeCachedVersion(layer, version);
        m_statusLabel->setText(res.message);
        if (res.success) {
            if (t.releases.isEmpty()) {
                populateCachedOnly(layer);
            } else {
                t.releases[row].isCached = false;
                t.table->item(row, 3)->setText(QStringLiteral("Online"));
            }
        }
    });

    return page;
}

void ReleaseManagerDialog::populateCachedOnly(LayerType layer) {
    auto& tab = m_layerTabs[layer];
    tab.releases.clear();
    const QStringList cached = m_releaseManager.cachedVersions(layer);
    tab.table->setRowCount(cached.size());
    for (int i = 0; i < cached.size(); ++i) {
        tab.table->setItem(i, 0, new QTableWidgetItem(cached[i]));
        tab.table->setItem(i, 1, new QTableWidgetItem(QStringLiteral("—")));
        tab.table->setItem(i, 2, new QTableWidgetItem(QStringLiteral("(Local cache)")));
        tab.table->setItem(i, 3, new QTableWidgetItem(QStringLiteral("Cached")));
    }
}

void ReleaseManagerDialog::populateReleases(LayerType layer,
                                            const QVector<ReleaseInfo>& releases) {
    auto& tab = m_layerTabs[layer];
    tab.releases = releases;
    tab.table->setRowCount(releases.size());
    for (int i = 0; i < releases.size(); ++i) {
        const ReleaseInfo& r = releases[i];
        tab.table->setItem(i, 0, new QTableWidgetItem(r.version));
        tab.table->setItem(
            i, 1,
            new QTableWidgetItem(r.publishedAt.isValid()
                                     ? r.publishedAt.toString(QStringLiteral("yyyy-MM-dd"))
                                     : QStringLiteral("—")));
        tab.table->setItem(i, 2, new QTableWidgetItem(r.primaryAsset.name));
        tab.table->setItem(
            i, 3,
            new QTableWidgetItem(r.isCached ? QStringLiteral("Cached") : QStringLiteral("Online")));
    }
}

} // namespace vkiz
