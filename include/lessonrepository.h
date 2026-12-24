#pragma once

#include <QString>
#include <QtGlobal>
#include <vector>

struct LessonRecord {
    QString title;
    QString markdown;
};

class LessonRepository final {
public:
    bool ensureBuiltInLessons(QString &error) const;
    std::vector<LessonRecord> list(QString &error) const;
    bool addImported(const QString &title, const QString &markdown, qint64 teacherId,
                     QString &error) const;
};
