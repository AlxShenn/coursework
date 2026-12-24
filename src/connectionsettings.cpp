#include "connectionsettings.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace {
QString appConfigDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString passwordFilePath()
{
    return QDir(appConfigDirectory()).filePath(QStringLiteral("pgpass"));
}

QString settingsFilePath()
{
    return QDir(appConfigDirectory()).filePath(QStringLiteral("settings.ini"));
}

QString environmentOrSetting(const QSettings &store, const char *environmentName,
                             const QString &settingKey, const QString &defaultValue)
{
    const QString environmentValue = qEnvironmentVariable(environmentName);
    if (!environmentValue.isEmpty()) {
        return environmentValue;
    }
    return store.value(settingKey, defaultValue).toString();
}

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
        error = QStringLiteral("Не удалось создать каталог настроек приложения.");
        return false;
    }
#if defined(Q_OS_UNIX)
    const auto permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                             QFileDevice::ExeOwner;
    if (!QFile::setPermissions(directory, permissions)) {
        error = QStringLiteral("Не удалось защитить каталог настроек приложения.");
        return false;
    }
#endif
    return true;
}

bool writePasswordFile(const ConnectionSettings &settings, QString &error)
{
    if (settings.password.contains(QLatin1Char('\n')) ||
        settings.password.contains(QLatin1Char('\r'))) {
        error = QStringLiteral("Пароль не должен содержать символы перевода строки.");
        return false;
    }
    if (!ensurePrivateConfigDirectory(error)) {
        return false;
    }

    QFile file(passwordFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        error = QStringLiteral("Не удалось сохранить пароль подключения: %1")
                    .arg(file.errorString());
        return false;
    }
#if defined(Q_OS_UNIX)
    const auto permissions = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    if (!file.setPermissions(permissions)) {
        const QString reason = file.errorString();
        file.close();
        QFile::remove(passwordFilePath());
        error = QStringLiteral("Не удалось ограничить доступ к файлу пароля: %1").arg(reason);
        return false;
    }
#endif

    QByteArray line = escapePgPassField(settings.host.trimmed());
    line.append(':');
    line.append(QByteArray::number(settings.port));
    line.append(':');
    line.append(escapePgPassField(settings.databaseName.trimmed()));
    line.append(':');
    line.append(escapePgPassField(settings.userName.trimmed()));
    line.append(':');
    line.append(escapePgPassField(settings.password));
    line.append('\n');

    if (file.write(line) != line.size() || !file.flush()) {
        error = QStringLiteral("Не удалось записать пароль подключения: %1")
                    .arg(file.errorString());
        file.close();
        QFile::remove(passwordFilePath());
        return false;
    }
    file.close();
#if defined(Q_OS_UNIX)
    if (!QFile::setPermissions(passwordFilePath(),
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        QFile::remove(passwordFilePath());
        error = QStringLiteral("Не удалось защитить файл с паролем подключения.");
        return false;
    }
#endif
    return true;
}

bool removePasswordFile(QString &error)
{
    const QString path = passwordFilePath();
    if (QFileInfo::exists(path) && !QFile::remove(path)) {
        error = QStringLiteral("Не удалось удалить сохранённый пароль подключения.");
        return false;
    }
    if (qgetenv("PGPASSFILE") == QFile::encodeName(path)) {
        qunsetenv("PGPASSFILE");
    }
    return true;
}
}

ConnectionSettings ConnectionSettingsStore::load()
{
    QSettings store(settingsFilePath(), QSettings::IniFormat);
    ConnectionSettings settings;
    settings.host = environmentOrSetting(store, "PGHOST", QStringLiteral("database/host"),
                                         QStringLiteral("localhost"));
    settings.databaseName = environmentOrSetting(
        store, "PGDATABASE", QStringLiteral("database/name"),
        QStringLiteral("cryptomath_educator"));
    settings.userName = environmentOrSetting(store, "PGUSER", QStringLiteral("database/user"),
                                              QStringLiteral("cryptomath_app"));

    bool portOk = false;
    const QString environmentPort = qEnvironmentVariable("PGPORT");
    if (!environmentPort.isEmpty()) {
        const int parsedPort = environmentPort.toInt(&portOk);
        settings.port = portOk ? parsedPort : 5432;
    } else {
        settings.port = store.value(QStringLiteral("database/port"), 5432).toInt();
    }

    settings.password = qEnvironmentVariable("PGPASSWORD");
    settings.teacherSetupToken = teacherSetupToken();
    settings.rememberPassword = store.value(QStringLiteral("database/rememberPassword"), true).toBool();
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
    return store.contains(QStringLiteral("database/host"));
}

bool ConnectionSettingsStore::save(const ConnectionSettings &settings, QString &error)
{
    error.clear();
    if (settings.host.trimmed().isEmpty() || settings.databaseName.trimmed().isEmpty() ||
        settings.userName.trimmed().isEmpty() || settings.port < 1 || settings.port > 65535) {
        error = QStringLiteral("Заполните адрес, порт, имя базы и пользователя.");
        return false;
    }
    if (settings.host.contains(QLatin1Char('\n')) || settings.host.contains(QLatin1Char('\r')) ||
        settings.databaseName.contains(QLatin1Char('\n')) || settings.databaseName.contains(QLatin1Char('\r')) ||
        settings.userName.contains(QLatin1Char('\n')) || settings.userName.contains(QLatin1Char('\r'))) {
        error = QStringLiteral("Параметры подключения содержат недопустимые символы.");
        return false;
    }
    if (!ensurePrivateConfigDirectory(error)) {
        return false;
    }

    QSettings store(settingsFilePath(), QSettings::IniFormat);
    store.setValue(QStringLiteral("database/host"), settings.host.trimmed());
    store.setValue(QStringLiteral("database/port"), settings.port);
    store.setValue(QStringLiteral("database/name"), settings.databaseName.trimmed());
    store.setValue(QStringLiteral("database/user"), settings.userName.trimmed());
    store.setValue(QStringLiteral("database/rememberPassword"), settings.rememberPassword);
    store.setValue(QStringLiteral("database/teacherSetupToken"), settings.teacherSetupToken);
    store.sync();
    if (store.status() != QSettings::NoError) {
        error = QStringLiteral("Не удалось сохранить настройки подключения.");
        return false;
    }
#if defined(Q_OS_UNIX)
    if (!QFile::setPermissions(store.fileName(),
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        error = QStringLiteral("Не удалось защитить файл настроек подключения.");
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
    return store.value(QStringLiteral("database/teacherSetupToken")).toString();
}

void ConnectionSettingsStore::clearTeacherSetupToken()
{
    QSettings store(settingsFilePath(), QSettings::IniFormat);
    store.remove(QStringLiteral("database/teacherSetupToken"));
    store.sync();
    qunsetenv("CRYPTOMATH_ADMIN_SETUP_TOKEN");
}
