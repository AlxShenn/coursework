#pragma once

#include <QString>
#include <QtGlobal>
#include <string>

using namespace std;

enum class UserRole {
    Student,
    Teacher
};

struct User {
    qint64 id = 0;
    QString username;
    UserRole role = UserRole::Student;
};
