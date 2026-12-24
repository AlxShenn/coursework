#include "authdialog.h"
#include "connectiondialog.h"
#include "connectionsettings.h"
#include "database.h"
#include "mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QObject>
#include <string>

using namespace std;

// Зарезервированный код выхода для «выйти из профиля и показать окно входа снова»:
// обычный выход из Qt имеет код 0, поэтому цикл ниже отличает эти два случая.
constexpr int logoutRequestedExitCode = 74;

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setApplicationName(QString("CryptoMathEducator"));
    QCoreApplication::setOrganizationName(QString("CryptoMath"));
    QApplication::setApplicationDisplayName(QString("CryptoMath Educator"));
    Theme::apply(application);

    ConnectionSettingsStore::prepareLibpq();
    ConnectionSettings settings = ConnectionSettingsStore::load();
    QString error;
    Database &database = Database::instance();
    if (!ConnectionSettingsStore::hasConnectionProfile()) {
        ConnectionDialog connectionDialog(settings, QString());
        if (connectionDialog.exec() != QDialog::Accepted) {
            return 0;
        }
    } else if (!database.open(settings, error)) {
        database.close();
        ConnectionDialog connectionDialog(settings, error);
        if (connectionDialog.exec() != QDialog::Accepted) {
            return 0;
        }
    } else {
        error = database.checkSchema();
        if (!error.isEmpty()) {
            database.close();
            ConnectionDialog connectionDialog(settings, error);
            if (connectionDialog.exec() != QDialog::Accepted) {
                return 0;
            }
        }
    }

    while (true) {
        AuthDialog login;
        if (login.exec() != QDialog::Accepted) {
            return 0;
        }

        MainWindow window(login.authenticatedUser());
        QObject::connect(&window, &MainWindow::logoutRequested, &application,
                         [&application] { application.exit(logoutRequestedExitCode); });
        window.show();

        const int result = application.exec();
        if (result != logoutRequestedExitCode) {
            return result;
        }
    }
}
