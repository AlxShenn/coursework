#include "lessonrepository.h"

#include "database.h"

#include <QByteArray>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariantList>

#include <utility>

namespace {

struct BuiltInLesson {
    const char *key;
    const char *title;
    const char *resource;
};

// Граница CMake/Qt-ресурсы → SQL: файлы из resources.qrc вшиваются в исполняемый
// файл и открываются как ":/lectures/...", затем текст Markdown попадает в lesson.content_md.
const BuiltInLesson builtInLessons[] = {
    {"algebra", "Алгебраические структуры", ":/lectures/algebra.md"},
    {"modular-arithmetic", "Сравнения по модулю", ":/lectures/modular_arithmetic.md"},
    {"primes-euler", "Простые числа и функция Эйлера", ":/lectures/primes_euler.md"},
    {"euclid-inverse", "Алгоритм Евклида и обратный элемент", ":/lectures/euclid_inverse.md"},
    {"cpp-examples", "Реализация на C++", ":/lectures/cpp_examples.md"}
};

bool run(QSqlQuery &query, const QString &sql, const QVariantList &binds, QString &error)
{
    if (!query.prepare(sql)) {
        error = Database::userMessage(query.lastError());
        return false;
    }
    for (const QVariant &value : binds) {
        query.addBindValue(value);
    }
    if (!query.exec()) {
        error = Database::userMessage(query.lastError());
        return false;
    }
    return true;
}

} // namespace

bool LessonRepository::ensureBuiltInLessons(QString &error) const
{
    error.clear();
    QSqlDatabase database = Database::instance().connection();
    if (!database.transaction()) {
        error = Database::userMessage(database.lastError());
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
        if (!run(query,
                 QStringLiteral("INSERT INTO lesson (lesson_key, title, content_md, is_builtin) "
                                "VALUES (?, ?, ?, TRUE) ON CONFLICT (lesson_key) DO NOTHING"),
                 {QString::fromUtf8(lesson.key), QString::fromUtf8(lesson.title),
                  QString::fromUtf8(content)},
                 error)) {
            database.rollback();
            return false;
        }
    }
    if (!database.commit()) {
        error = Database::userMessage(database.lastError());
        database.rollback();
        return false;
    }
    return true;
}

std::vector<LessonRecord> LessonRepository::list(QString &error) const
{
    error.clear();
    std::vector<LessonRecord> result;
    QSqlQuery query(Database::instance().connection());
    if (!query.exec(QStringLiteral(
            "SELECT title, content_md "
            "FROM lesson ORDER BY is_builtin DESC, "
            "CASE lesson_key WHEN 'algebra' THEN 1 WHEN 'modular-arithmetic' THEN 2 "
            "WHEN 'primes-euler' THEN 3 WHEN 'euclid-inverse' THEN 4 "
            "WHEN 'cpp-examples' THEN 5 ELSE 100 END, title COLLATE \"C\" ASC, lesson_id ASC"))) {
        error = Database::userMessage(query.lastError());
        return result;
    }
    while (query.next()) {
        LessonRecord lesson;
        lesson.title = query.value(0).toString();
        lesson.markdown = query.value(1).toString();
        result.push_back(std::move(lesson));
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

    // Проверка role = 'teacher' в самом SQL не даёт импортировать лекцию под чужим id.
    QSqlQuery query(Database::instance().connection());
    if (!run(query,
             QStringLiteral("INSERT INTO lesson (lesson_key, title, content_md, is_builtin, created_by) "
                            "SELECT ?, ?, ?, FALSE, user_id FROM app_user "
                            "WHERE user_id = ? AND role = 'teacher'"),
             {QStringLiteral("imported-%1").arg(
                  QUuid::createUuid().toString(QUuid::WithoutBraces)),
              cleanTitle, markdown, teacherId},
             error)) {
        return false;
    }
    if (query.numRowsAffected() != 1) {
        error = QStringLiteral("Импорт лекций доступен только преподавателю.");
        return false;
    }
    return true;
}
