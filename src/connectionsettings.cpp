#include "connectionsettings.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <string>

using namespace std;

namespace {

QString appConfigDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString passwordFilePath()
{
    return QDir(appConfigDirectory()).filePath(QString("pgpass"));
}

QString settingsFilePath()
{
    return QDir(appConfigDirectory()).filePath(QString("settings.ini"));
}

QString environmentOrSetting(const QSettings &store, const char *environmentName,
                             const QString &settingKey, const QString &defaultValue)
{
    const QString environmentValue = qEnvironmentVariable(environmentName);
    return environmentValue.isEmpty() ? store.value(settingKey, defaultValue).toString()
                                      : environmentValue;
}

// Граница C++/Qt → libpq: файл .pgpass имеет формат host:port:db:user:password,
// где ':' и '\' в полях экранируются обратным слешем. Переменная PGPASSFILE
// указывает libpq, откуда брать пароль при подключении QPSQL.
QByteArray escapePgPassField(const QString &field)
{
    const QByteArray input = field.toUtf8();
    QByteArray escaped;
    escaped.reserve(input.size());
    for (const char character : input) {
        if (character == ':' || character == '\\') {
            escaped.append('\\');
        }
        escaped.append(character);
    }
    return escaped;
}

bool ensurePrivateConfigDirectory(QString &error)
{
    const QString directory = appConfigDirectory();
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        error = QString("Не удалось создать каталог настроек приложения.");
        return false;
    }
#if defined(Q_OS_UNIX)
    if (!QFile::setPermissions(directory,
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                   QFileDevice::ExeOwner)) {
        error = QString("Не удалось защитить каталог настроек приложения.");
        return false;
    }
#endif
    return true;
}

bool writePasswordFile(const ConnectionSettings &settings, QString &error)
{
    if (settings.password.contains('\n') || settings.password.contains('\r')) {
        error = QString("Пароль не должен содержать символы перевода строки.");
        return false;
    }
    if (!ensurePrivateConfigDirectory(error)) {
        return false;
    }

    QFile file(passwordFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        error = QString("Не удалось сохранить пароль подключения: %1")
                    .arg(file.errorString());
        return false;
    }
#if defined(Q_OS_UNIX)
    const auto permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    if (!file.setPermissions(permissions)) {
        const QString reason = file.errorString();
        file.close();
        QFile::remove(passwordFilePath());
        error = QString("Не удалось ограничить доступ к файлу пароля: %1").arg(reason);
        return false;
    }
#endif

    QByteArray line = escapePgPassField(settings.host.trimmed()) + ':' +
                      QByteArray::number(settings.port) + ':' +
                      escapePgPassField(settings.databaseName.trimmed()) + ':' +
                      escapePgPassField(settings.userName.trimmed()) + ':' +
                      escapePgPassField(settings.password) + '\n';
    if (file.write(line) != line.size() || !file.flush()) {
        error = QString("Не удалось записать пароль подключения: %1")
                    .arg(file.errorString());
        file.close();
        QFile::remove(passwordFilePath());
        return false;
    }
    file.close();
#if defined(Q_OS_UNIX)
    if (!QFile::setPermissions(passwordFilePath(), permissions)) {
        QFile::remove(passwordFilePath());
        error = QString("Не удалось защитить файл с паролем подключения.");
        return false;
    }
#endif
    return true;
}

bool removePasswordFile(QString &error)
{
    const QString path = passwordFilePath();
    if (QFileInfo::exists(path) && !QFile::remove(path)) {
        error = QString("Не удалось удалить сохранённый пароль подключения.");
        return false;
    }
    if (qgetenv("PGPASSFILE") == QFile::encodeName(path)) {
        qunsetenv("PGPASSFILE");
    }
    return true;
}

bool hasNewline(const QString &text)
{
    return text.contains('\n') || text.contains('\r');
}

} // namespace

ConnectionSettings ConnectionSettingsStore::load()
{
    QSettings store(settingsFilePath(), QSettings::IniFormat);
    ConnectionSettings settings;
    settings.host = environmentOrSetting(store, "PGHOST", QString("database/host"),
                                         QString("localhost"));
    settings.databaseName = environmentOrSetting(
        store, "PGDATABASE", QString("database/name"),
        QString("cryptomath_educator"));
    settings.userName = environmentOrSetting(store, "PGUSER", QString("database/user"),
                                              QString("cryptomath_app"));

    const QString environmentPort = qEnvironmentVariable("PGPORT");
    bool portOk = false;
    const int parsedPort = environmentPort.toInt(&portOk);
    settings.port = !environmentPort.isEmpty() && portOk
                        ? parsedPort
                        : store.value(QString("database/port"), 5432).toInt();

    settings.password = qEnvironmentVariable("PGPASSWORD");
    settings.teacherSetupToken = teacherSetupToken();
    settings.rememberPassword = store.value(QString("database/rememberPassword"), true).toBool();
    return settings;
}

bool ConnectionSettingsStore::hasConnectionProfile()
{
    if (!qEnvironmentVariable("PGHOST").isEmpty() ||
        !qEnvironmentVariable("PGPORT").isEmpty() ||
        !qEnvironmentVariable("PGDATABASE").isEmpty() ||
        !qEnvironmentVariable("PGUSER").isEmpty()) {
        return true;
    }
    QSettings store(settingsFilePath(), QSettings::IniFormat);
    return store.contains(QString("database/host"));
}

bool ConnectionSettingsStore::save(const ConnectionSettings &settings, QString &error)
{
    error.clear();
    if (settings.host.trimmed().isEmpty() || settings.databaseName.trimmed().isEmpty() ||
        settings.userName.trimmed().isEmpty() || settings.port < 1 || settings.port > 65535) {
        error = QString("Заполните адрес, порт, имя базы и пользователя.");
        return false;
    }
    if (hasNewline(settings.host) || hasNewline(settings.databaseName) ||
        hasNewline(settings.userName)) {
        error = QString("Параметры подключения содержат недопустимые символы.");
        return false;
    }
    if (!ensurePrivateConfigDirectory(error)) {
        return false;
    }

    QSettings store(settingsFilePath(), QSettings::IniFormat);
    store.setValue(QString("database/host"), settings.host.trimmed());
    store.setValue(QString("database/port"), settings.port);
    store.setValue(QString("database/name"), settings.databaseName.trimmed());
    store.setValue(QString("database/user"), settings.userName.trimmed());
    store.setValue(QString("database/rememberPassword"), settings.rememberPassword);
    store.setValue(QString("database/teacherSetupToken"), settings.teacherSetupToken);
    store.sync();
    if (store.status() != QSettings::NoError) {
        error = QString("Не удалось сохранить настройки подключения.");
        return false;
    }
#if defined(Q_OS_UNIX)
    if (!QFile::setPermissions(store.fileName(),
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        error = QString("Не удалось защитить файл настроек подключения.");
        return false;
    }
#endif

    if (settings.rememberPassword && !settings.password.isEmpty()) {
        if (!writePasswordFile(settings, error)) {
            return false;
        }
        qputenv("PGPASSFILE", QFile::encodeName(passwordFilePath()));
    } else if (!settings.rememberPassword && !removePasswordFile(error)) {
        return false;
    }
    return true;
}

void ConnectionSettingsStore::prepareLibpq()
{
    const QString path = passwordFilePath();
    if (QFileInfo::exists(path)) {
        qputenv("PGPASSFILE", QFile::encodeName(path));
    }
}

QString ConnectionSettingsStore::teacherSetupToken()
{
    const QString environmentToken = qEnvironmentVariable("CRYPTOMATH_ADMIN_SETUP_TOKEN");
    if (!environmentToken.isEmpty()) {
        return environmentToken;
    }
    QSettings store(settingsFilePath(), QSettings::IniFormat);
    return store.value(QString("database/teacherSetupToken")).toString();
}

void ConnectionSettingsStore::clearTeacherSetupToken()
{
    QSettings store(settingsFilePath(), QSettings::IniFormat);
    store.remove(QString("database/teacherSetupToken"));
    store.sync();
    qunsetenv("CRYPTOMATH_ADMIN_SETUP_TOKEN");
}
