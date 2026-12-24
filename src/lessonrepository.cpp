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

using namespace std;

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
    // Сидирование всех пяти лекций идёт одной транзакцией: либо весь комплект
    // появится в базе, либо ни одной половинки. Для каждого шага сохраняем
    // контекст (ключ лекции), чтобы администратор видел, где именно упало.
    QSqlDatabase database = Database::instance().connection();
    if (!database.transaction()) {
        error = Database::userMessage(database.lastError());
        return false;
    }

    QSqlQuery query(database);
    const QString insertSql = QString(
        "INSERT INTO lesson (lesson_key, title, content_md, is_builtin) "
        "VALUES (?, ?, ?, TRUE) ON CONFLICT (lesson_key) DO NOTHING");
    if (!query.prepare(insertSql)) {
        error = Database::userMessage(query.lastError());
        database.rollback();
        return false;
    }

    for (const BuiltInLesson &lesson : builtInLessons) {
        QFile file(QString::fromUtf8(lesson.resource));
        if (!file.open(QIODevice::ReadOnly)) {
            error = QString("Не удалось прочитать встроенную лекцию «%1»: %2")
                        .arg(QString::fromUtf8(lesson.title), file.errorString());
            database.rollback();
            return false;
        }
        const QByteArray content = file.readAll();
        if (content.isEmpty() || content.size() > 1024 * 1024) {
            error = QString("Встроенная лекция «%1» пуста или превышает 1 МиБ.")
                        .arg(QString::fromUtf8(lesson.title));
            database.rollback();
            return false;
        }
        query.bindValue(0, QString::fromUtf8(lesson.key));
        query.bindValue(1, QString::fromUtf8(lesson.title));
        query.bindValue(2, QString::fromUtf8(content));
        if (!query.exec()) {
            error = QString("Не удалось загрузить лекцию «%1»: %2")
                        .arg(QString::fromUtf8(lesson.title),
                             Database::userMessage(query.lastError()));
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

vector<LessonRecord> LessonRepository::list(QString &error) const
{
    error.clear();
    vector<LessonRecord> result;
    QSqlQuery query(Database::instance().connection());
    if (!query.exec(QString(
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

QString LessonRepository::addImported(const QString &title, const QString &markdown,
                                      qint64 teacherId) const
{
    QString error;
    const QString cleanTitle = title.trimmed();
    const QByteArray content = markdown.toUtf8();
    if (teacherId <= 0) {
        error = QString("Импорт лекций доступен только преподавателю.");
        return error;
    }
    if (cleanTitle.isEmpty() || cleanTitle.size() > 200) {
        error = QString("Название лекции должно содержать от 1 до 200 символов.");
        return error;
    }
    if (content.isEmpty() || content.size() > 1024 * 1024) {
        error = QString("Файл Markdown должен быть непустым и не превышать 1 МиБ.");
        return error;
    }
    if (content.contains('\0')) {
        error = QString("Текст лекции не может содержать нулевой байт.");
        return error;
    }

    // Проверка role = 'teacher' в самом SQL не даёт импортировать лекцию под чужим id.
    QSqlQuery query(Database::instance().connection());
    if (!run(query,
             QString("INSERT INTO lesson (lesson_key, title, content_md, is_builtin, created_by) "
                            "SELECT ?, ?, ?, FALSE, user_id FROM app_user "
                            "WHERE user_id = ? AND role = 'teacher'"),
             {QString("imported-%1").arg(
                  QUuid::createUuid().toString(QUuid::WithoutBraces)),
              cleanTitle, markdown, teacherId},
             error)) {
        return error;
    }
    if (query.numRowsAffected() != 1) {
        error = QString("Импорт лекций доступен только преподавателю.");
        return error;
    }
    return QString();
}
