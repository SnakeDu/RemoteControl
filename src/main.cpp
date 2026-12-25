#include <QApplication>
#include "MainWindow.h"
#include "SettingsManager.h"
#include "LanguageManager.h"
#include "Version.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setOrganizationName(APP_ORG);
    app.setApplicationName(APP_NAME);

    LanguageManager::setCurrent(SettingsManager::instance().language());

    MainWindow window;
    window.show();

    return app.exec();
}
