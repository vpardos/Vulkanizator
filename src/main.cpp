/**
 * @file main.cpp
 * @brief Application entry point for Vulkanizator.
 */

#include "core/SettingsStore.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QIcon>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    Q_INIT_RESOURCE(resources);
    app.setApplicationName(QStringLiteral("Vulkanizator"));
    app.setOrganizationName(QStringLiteral("Vulkanizator"));
    app.setApplicationVersion(QStringLiteral(VULKANIZATOR_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/vulkanizator.png")));

    vkiz::SettingsStore store;
    const vkiz::AppSettings settings = store.loadSettings();
    if (settings.theme != QStringLiteral("system")) {
        QFile qss(QStringLiteral(":/styles/dark_theme.qss"));
        if (qss.open(QIODevice::ReadOnly)) {
            app.setStyleSheet(QString::fromUtf8(qss.readAll()));
        }
    }

    vkiz::MainWindow window;
    window.show();
    return app.exec();
}
