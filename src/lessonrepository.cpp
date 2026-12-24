#include "lessonrepository.h"

#include "database.h"

#include <QByteArray>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

#include <utility>

using namespace std;

namespace {
struct BuiltInLesson {
    const char *key;
    const char *title;
    const char *resource;
};

const BuiltInLesson builtInLessons[] = {
    {"algebra", "Алгебраические структуры", ":/lectures/algebra.md"},
    {"modular-arithmetic", "Сравнения по модулю", ":/lectures/modular_arithmetic.md"},
    {"primes-euler", "Простые числа и функция Эйлера", ":/lectures/primes_euler.md"},
    {"euclid-inverse", "Алгоритм Евклида и обратный элемент", ":/lectures/euclid_inverse.md"},
    {"cpp-examples", "Реализация на C++", ":/lectures/cpp_examples.md"}
};

QString sqlFailure(const QSqlError &cause)
{
    return Database::userMessage(cause);
}
}

bool LessonRepository::ensureBuiltInLessons(QString &error) const
{
    error.clear();
    QSqlDatabase database = Database::instance().connection();
    if (!database.transaction()) {
        error = sqlFailure(database.lastError());
        return false;
    }

    for (const BuiltInLesson &lesson : builtInLessons) {
        QFile file(QString::fromUtf8(lesson.resource));
        if (!file.open(QIODevice::ReadOnly)) {
            database.rollback();
            error = QStringLiteral("Не удалось прочитать встроенную лекцию: %1").arg(file.fileName());
            return false;
        }
        const QByteArray content = file.readAll();
        if (content.isEmpty() || content.size() > 1024 * 1024) {
            database.rollback();
            error = QStringLiteral("Встроенная лекция пуста или превышает допустимый размер.");
            return false;
        }
        QSqlQuery query(database);
        if (!query.prepare(QStringLiteral(
                "INSERT INTO lesson (lesson_key, title, content_md, is_builtin) "
                "VALUES (?, ?, ?, TRUE) ON CONFLICT (lesson_key) DO NOTHING"))) {
            database.rollback();
            error = sqlFailure(query.lastError());
            return false;
        }
        query.addBindValue(QString::fromUtf8(lesson.key));
        query.addBindValue(QString::fromUtf8(lesson.title));
        query.addBindValue(QString::fromUtf8(content));
        if (!query.exec()) {
            database.rollback();
            error = sqlFailure(query.lastError());
            return false;
        }
    }
    if (!database.commit()) {
        error = sqlFailure(database.lastError());
        database.rollback();
        return false;
    }
    return true;
}

vector<LessonRecord> LessonRepository::list(QString &error) const
{
    error.clear();
    vector<LessonRecord> result;
    QSqlQuery query(Database::instance().connection());
    if (!query.exec(QStringLiteral(
            "SELECT title, content_md "
            "FROM lesson ORDER BY is_builtin DESC, "
            "CASE lesson_key WHEN 'algebra' THEN 1 WHEN 'modular-arithmetic' THEN 2 "
            "WHEN 'primes-euler' THEN 3 WHEN 'euclid-inverse' THEN 4 "
            "WHEN 'cpp-examples' THEN 5 ELSE 100 END, title COLLATE \"C\" ASC, lesson_id ASC"))) {
        error = sqlFailure(query.lastError());
        return result;
    }
    while (query.next()) {
        LessonRecord lesson;
        lesson.title = query.value(0).toString();
        lesson.markdown = query.value(1).toString();
        result.push_back(move(lesson));
    }
    return result;
}

bool LessonRepository::addImported(const QString &title, const QString &markdown,
                                  qint64 teacherId, QString &error) const
{
    error.clear();
    const QString cleanTitle = title.trimmed();
    const QByteArray content = markdown.toUtf8();
    if (teacherId <= 0) {
        error = QStringLiteral("Импорт лекций доступен только преподавателю.");
        return false;
    }
    if (cleanTitle.isEmpty() || cleanTitle.size() > 200) {
        error = QStringLiteral("Название лекции должно содержать от 1 до 200 символов.");
        return false;
    }
    if (content.isEmpty() || content.size() > 1024 * 1024) {
        error = QStringLiteral("Файл Markdown должен быть непустым и не превышать 1 МиБ.");
        return false;
    }
    if (content.contains('\0')) {
        error = QStringLiteral("Текст лекции не может содержать нулевой байт.");
        return false;
    }

    QSqlQuery query(Database::instance().connection());
    if (!query.prepare(QStringLiteral(
            "INSERT INTO lesson (lesson_key, title, content_md, is_builtin, created_by) "
            "SELECT ?, ?, ?, FALSE, user_id FROM app_user "
            "WHERE user_id = ? AND role = 'teacher'"))) {
        error = sqlFailure(query.lastError());
        return false;
    }
    query.addBindValue(QStringLiteral("imported-%1").arg(
        QUuid::createUuid().toString(QUuid::WithoutBraces)));
    query.addBindValue(cleanTitle);
    query.addBindValue(markdown);
    query.addBindValue(teacherId);
    if (!query.exec()) {
        error = sqlFailure(query.lastError());
        return false;
    }
    if (query.numRowsAffected() != 1) {
        error = QStringLiteral("Импорт лекций доступен только преподавателю.");
        return false;
    }
    return true;
}
