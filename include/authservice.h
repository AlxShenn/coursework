#pragma once

#include "user.h"

#include <QString>
#include <optional>

class AuthService final {
public:
    bool hasAccounts(bool &hasAccounts, QString &error) const;
    bool hasTeacher(bool &hasTeacher, QString &error) const;
    bool registerStudent(const QString &username, const QString &password,
                         User &createdUser, QString &error) const;
    bool registerTeacher(const QString &username, const QString &password,
                         const QString &setupCode, User &createdUser,
                         QString &error) const;
    std::optional<User> authenticate(const QString &username, const QString &password,
                                     QString &error) const;
};
