#pragma once

#include <QString>
#include <string>

using namespace std;

struct ConnectionSettings {
    QString host = QString("localhost");
    int port = 5432;
    QString databaseName = QString("cryptomath_educator");
    QString userName = QString("cryptomath_app");
    QString password;
    QString teacherSetupToken;
    bool rememberPassword = true;
};

class ConnectionSettingsStore {
public:
    static ConnectionSettings load();
    static bool hasConnectionProfile();
    // В отличие от репозиториев, возвращает текст ошибки (пустая строка = успех).
    static QString save(const ConnectionSettings &settings);
    static void prepareLibpq();
    static QString teacherSetupToken();
    static void clearTeacherSetupToken();
};
