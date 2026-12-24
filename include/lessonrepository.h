#pragma once

#include <QString>
#include <QtGlobal>
#include <vector>

using namespace std;

struct LessonRecord {
    QString title;
    QString markdown;
};

class LessonRepository {
public:
    bool ensureBuiltInLessons(QString &error) const;
    vector<LessonRecord> list(QString &error) const;
    // Импорт возвращает текст ошибки напрямую: вызывающему нужен только он.
    QString addImported(const QString &title, const QString &markdown, qint64 teacherId) const;
};
