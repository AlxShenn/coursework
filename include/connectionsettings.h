#pragma once

#include <QString>

struct ConnectionSettings {
    QString host = QStringLiteral("localhost");
    int port = 5432;
    QString databaseName = QStringLiteral("cryptomath_educator");
    QString userName = QStringLiteral("cryptomath_app");
    QString password;
    QString teacherSetupToken;
    bool rememberPassword = true;
};

class ConnectionSettingsStore final {
public:
    static ConnectionSettings load();
    static bool hasConnectionProfile();
    static bool save(const ConnectionSettings &settings, QString &error);
    static void prepareLibpq();
    static QString teacherSetupToken();
    static void clearTeacherSetupToken();
};
