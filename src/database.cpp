#include "database.h"

#include <QCoreApplication>
#include <QMap>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace {

// Коды SQLSTATE приходят от PostgreSQL через драйвер Qt QPSQL (обёртку над libpq).
// Пользователю показываем понятное сообщение вместо сырого текста ошибки сервера.
QString userMessageForCode(const QString &code)
{
    static const QMap<QString, QString> messages = {
        {"28P01", "Не удалось подключиться. Проверьте настройки или обратитесь к администратору."},
        {"28000", "Не удалось подключиться. Проверьте настройки или обратитесь к администратору."},
        {"3D000", "Не найдены данные учебной группы. Обратитесь к администратору."},
        {"42P01", "Приложение не настроено для работы. Обратитесь к администратору."},
        {"3F000", "Приложение не настроено для работы. Обратитесь к администратору."},
        {"42501", "Недостаточно прав для выполнения действия. Обратитесь к администратору."},
        {"23505", "Такая запись уже существует."},
        {"23503", "Связанная запись недоступна. Обновите страницу и повторите попытку."}
    };
    if (messages.contains(code)) {
        return messages.value(code);
    }
    if (code.startsWith("08")) {
        return "Соединение потеряно. Проверьте подключение и повторите попытку.";
    }
    return "Не удалось выполнить действие. Повторите попытку или обратитесь к администратору.";
}

} // namespace

Database &Database::instance()
{
    static Database database;
    return database;
}

Database::~Database()
{
    close();
}

bool Database::open(const ConnectionSettings &settings, QString &error)
{
    error.clear();
    close();

    if (settings.host.trimmed().isEmpty() || settings.databaseName.trimmed().isEmpty() ||
        settings.userName.trimmed().isEmpty() || settings.port < 1 || settings.port > 65535) {
        error = QStringLiteral("Неверно заполнены параметры подключения к базе данных.");
        return false;
    }

    // Граница C++/Qt → SQL: QPSQL — это плагин QtSql, который внутри вызывает C-библиотеку
    // libpq и отправляет SQL-запросы серверу PostgreSQL. Отдельного API-сервера нет.
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QPSQL"))) {
        error = QStringLiteral(
            "Не найден компонент подключения к хранилищу данных. "
            "Переустановите приложение или обратитесь к администратору.");
        return false;
    }

    mConnectionName = QStringLiteral("CryptoMathEducator-%1")
                          .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    mConnection = QSqlDatabase::addDatabase(QStringLiteral("QPSQL"), mConnectionName);
    if (!mConnection.isValid()) {
        error = QStringLiteral(
            "Не удалось загрузить компонент подключения к хранилищу данных. "
            "Обратитесь к администратору приложения.");
        close();
        return false;
    }
    mConnection.setHostName(settings.host.trimmed());
    mConnection.setDatabaseName(settings.databaseName.trimmed());
    mConnection.setUserName(settings.userName.trimmed());
    mConnection.setPort(settings.port);
    if (!settings.password.isEmpty()) {
        mConnection.setPassword(settings.password);
    }
    mConnection.setConnectOptions(
        QStringLiteral("connect_timeout=5;application_name=CryptoMathEducator"));

    if (!mConnection.open()) {
        const QString reason = userMessage(mConnection.lastError());
        close();
        error = QStringLiteral("Не удалось подключиться к хранилищу данных. %1\n\n"
                               "Проверьте адрес сервера и учётные данные, либо обратитесь к администратору.")
                    .arg(reason);
        return false;
    }
    return true;
}

bool Database::checkSchema(QString &error) const
{
    error.clear();
    if (!mConnection.isOpen()) {
        error = QStringLiteral("Нет соединения с хранилищем данных. Обратитесь к администратору.");
        return false;
    }

    // Граница C++ → SQL: схема создаётся скриптом database/schema.sql,
    // здесь лишь проверяем наличие всех таблиц и колонки role перед работой.
    QSqlQuery query(mConnection);
    if (!query.exec(QStringLiteral(
            "SELECT to_regclass('public.app_user') IS NOT NULL "
            "AND to_regclass('public.lesson') IS NOT NULL "
            "AND to_regclass('public.assessment_test') IS NOT NULL "
            "AND to_regclass('public.assessment_variant') IS NOT NULL "
            "AND to_regclass('public.test_assignment') IS NOT NULL "
            "AND to_regclass('public.assessment_attempt') IS NOT NULL "
            "AND to_regclass('public.assessment_answer') IS NOT NULL "
            "AND EXISTS (SELECT 1 FROM information_schema.columns "
            "WHERE table_schema = 'public' AND table_name = 'app_user' AND column_name = 'role')"))) {
        error = userMessage(query.lastError());
        return false;
    }
    if (!query.next() || !query.value(0).toBool()) {
        error = QStringLiteral(
            "Приложение не настроено для работы. Обратитесь к администратору.");
        return false;
    }
    return true;
}

void Database::close()
{
    if (mConnectionName.isEmpty()) {
        return;
    }
    mConnection.close();
    mConnection = QSqlDatabase();
    QSqlDatabase::removeDatabase(mConnectionName);
    mConnectionName.clear();
}

bool Database::isOpen() const
{
    return mConnection.isOpen();
}

QSqlDatabase Database::connection() const
{
    return mConnection;
}

QString Database::userMessage(const QSqlError &error)
{
    return userMessageForCode(error.nativeErrorCode());
}
