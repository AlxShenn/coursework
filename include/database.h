#pragma once

#include "connectionsettings.h"

#include <QSqlDatabase>
#include <QString>
#include <string>

using namespace std;

class QSqlError;

class Database {
public:
    static Database &instance();

    bool open(const ConnectionSettings &settings, QString &error);
    // Возвращает текст ошибки (пустая строка = схема в порядке).
    QString checkSchema() const;
    void close();
    bool isOpen() const;
    QSqlDatabase connection() const;

    static QString userMessage(const QSqlError &error);

private:
    Database() = default;
    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    QSqlDatabase mConnection;
    QString mConnectionName;
};
