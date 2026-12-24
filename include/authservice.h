#pragma once

#include "user.h"

#include <QString>
#include <optional>

using namespace std;

class AuthService {
public:
    bool hasAccounts(bool &hasAccounts, QString &error) const;
    bool hasTeacher(bool &hasTeacher, QString &error) const;
    bool registerStudent(const QString &username, const QString &password,
                         User &createdUser, QString &error) const;
    bool registerTeacher(const QString &username, const QString &password,
                         const QString &setupCode, User &createdUser,
                         QString &error) const;
    optional<User> authenticate(const QString &username, const QString &password,
                                     QString &error) const;

private:
    // Один запрос EXISTS для обоих публичных проверок; роль передаётся параметром,
    // а не подставляется в текст SQL.
    bool accountExists(const QString &condition, bool &result, QString &error) const;
};
