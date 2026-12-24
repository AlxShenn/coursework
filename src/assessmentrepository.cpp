#include "assessmentrepository.h"

#include "database.h"
#include "variantselector.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <QVariantList>

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>

namespace {

// Граница C++/Qt → SQL: unify prepare/bind/exec и перевод SQLSTATE в сообщение,
// чтобы в каждом из десятков запросов не повторять одну и ту же проверку.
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

// То же, но сразу читаем первую строку результата; если её нет, error не остаётся пустым.
bool runRow(QSqlQuery &query, const QString &sql, const QVariantList &binds, QString &error)
{
    if (!run(query, sql, binds, error)) {
        return false;
    }
    if (query.next()) {
        return true;
    }
    error = QStringLiteral("Не удалось выполнить действие. Повторите попытку или обратитесь к администратору.");
    return false;
}

// Откатываем транзакцию; error уже заполнен вызовом run().
bool cancel(QSqlDatabase &database)
{
    database.rollback();
    return false;
}

QJsonObject dataToJson(const ExerciseData &data)
{
    QJsonObject result;
    for (const auto &entry : data) {
        result.insert(QString::fromUtf8(entry.first.c_str()),
                      QString::fromUtf8(entry.second.c_str()));
    }
    return result;
}

ExerciseData dataFromJson(const QJsonObject &object)
{
    ExerciseData result;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.value().isString() || it.value().isDouble()) {
            result[it.key().toStdString()] = it.value().toVariant().toString().toStdString();
        }
    }
    return result;
}

QJsonArray questionsToJson(const std::vector<ExerciseSpec> &questions)
{
    QJsonArray result;
    for (const ExerciseSpec &question : questions) {
        QJsonObject item;
        item.insert(QStringLiteral("type"), QString::fromUtf8(question.type.c_str()));
        item.insert(QStringLiteral("data"), dataToJson(question.data));
        result.append(item);
    }
    return result;
}

bool questionsFromJson(const QJsonArray &array, std::vector<ExerciseSpec> &questions,
                       QString &error)
{
    questions.clear();
    if (array.isEmpty() || array.size() > 100) {
        error = QStringLiteral("В каждом варианте должно быть от 1 до 100 заданий.");
        return false;
    }
    for (const QJsonValue &value : array) {
        if (!value.isObject()) {
            error = QStringLiteral("В сохранённых данных теста найдено задание неверного формата.");
            return false;
        }
        const QJsonObject item = value.toObject();
        const std::string type = item.value(QStringLiteral("type")).toString().toStdString();
        const QJsonValue dataValue = item.value(QStringLiteral("data"));
        const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(type);
        if (!strategy || !dataValue.isObject()) {
            error = QStringLiteral("Тест содержит неизвестный тип задания или повреждённые данные.");
            return false;
        }
        ExerciseSpec question{type, dataFromJson(dataValue.toObject())};
        std::string validationError;
        if (!strategy->validateData(question.data, validationError)) {
            error = QStringLiteral("Некорректное условие задания: %1")
                        .arg(QString::fromUtf8(validationError.c_str()));
            return false;
        }
        questions.push_back(std::move(question));
    }
    return true;
}

bool validateDefinition(const AssessmentDefinition &definition, QString &error)
{
    if (definition.title.trimmed().isEmpty() || definition.title.size() > 200) {
        error = QStringLiteral("Название теста должно содержать от 1 до 200 символов.");
        return false;
    }
    if (definition.variants.empty() || definition.variants.size() > 20) {
        error = QStringLiteral("Количество вариантов должно быть от 1 до 20.");
        return false;
    }
    const std::size_t questionCount = definition.variants.front().questions.size();
    if (questionCount == 0 || questionCount > 100) {
        error = QStringLiteral("В каждом варианте должно быть от 1 до 100 заданий.");
        return false;
    }
    // Отпечаток JSON нужен, чтобы не допустить двух одинаковых вариантов.
    std::set<QByteArray> variantFingerprints;
    for (const AssessmentVariant &variant : definition.variants) {
        const QByteArray fingerprint =
            QJsonDocument(questionsToJson(variant.questions)).toJson(QJsonDocument::Compact);
        if (!variantFingerprints.insert(fingerprint).second) {
            error = QStringLiteral("Варианты теста должны отличаться хотя бы одним условием.");
            return false;
        }
        if (variant.questions.size() != questionCount) {
            error = QStringLiteral("Во всех вариантах должно быть одинаковое число заданий.");
            return false;
        }
        for (const ExerciseSpec &question : variant.questions) {
            const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(question.type);
            std::string validationError;
            if (!strategy || !strategy->validateData(question.data, validationError)) {
                error = strategy
                    ? QStringLiteral("Некорректное условие: %1")
                          .arg(QString::fromUtf8(validationError.c_str()))
                    : QStringLiteral("Неизвестный тип задания в тесте.");
                return false;
            }
        }
    }
    error.clear();
    return true;
}

bool insertDefinition(QSqlDatabase &database, const AssessmentDefinition &definition,
                      qint64 teacherId, const QString &builtInKey,
                      bool publish, QString &error)
{
    // Встроенные тесты обновляются по builtin_key (ON CONFLICT DO NOTHING),
    // поэтому повторный запуск не создаёт дубликатов.
    const bool builtIn = !builtInKey.isEmpty();
    const QString testSql = builtIn
        ? QStringLiteral("INSERT INTO assessment_test (title, created_at, is_builtin, builtin_key, is_published) "
                         "VALUES (?, CURRENT_TIMESTAMP, TRUE, ?, TRUE) "
                         "ON CONFLICT (builtin_key) DO NOTHING RETURNING test_id")
        : QStringLiteral("INSERT INTO assessment_test (title, created_by, is_builtin, is_published) "
                         "VALUES (?, ?, FALSE, ?) RETURNING test_id");
    const QVariantList testBinds = builtIn
        ? QVariantList{definition.title.trimmed(), builtInKey}
        : QVariantList{definition.title.trimmed(), teacherId, publish};

    QSqlQuery testQuery(database);
    if (!run(testQuery, testSql, testBinds, error)) {
        return cancel(database);
    }
    if (!testQuery.next()) {
        testQuery.finish();
        return true; // встроенный тест уже был в базе
    }
    const qint64 testId = testQuery.value(0).toLongLong();
    testQuery.finish();

    int variantNumber = 1;
    for (const AssessmentVariant &variant : definition.variants) {
        const QString questionsJson = QString::fromUtf8(
            QJsonDocument(questionsToJson(variant.questions)).toJson(QJsonDocument::Compact));
        QSqlQuery variantQuery(database);
        if (!run(variantQuery,
                 QStringLiteral("INSERT INTO assessment_variant (test_id, variant_number, questions) "
                                "VALUES (?, ?, CAST(? AS jsonb))"),
                 {testId, variantNumber++, questionsJson}, error)) {
            return cancel(database);
        }
    }
    return true;
}

bool readStoredQuestions(const QVariant &value, std::vector<ExerciseSpec> &questions,
                         QString &error)
{
    QJsonParseError parseError;
    // PostgreSQL хранит задания в колонке questions типа JSONB; Qt получает её как QString.
    const QJsonDocument document = QJsonDocument::fromJson(value.toString().toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        error = QStringLiteral("Не удалось открыть вариант теста. Обратитесь к преподавателю.");
        return false;
    }
    return questionsFromJson(document.array(), questions, error);
}

std::vector<StudentAssessmentResult> readDetailedResults(QSqlQuery &query, QString &error)
{
    std::vector<StudentAssessmentResult> result;
    std::map<qint64, std::size_t> resultIndexes;
    std::map<qint64, std::vector<ExerciseSpec>> questionsByAttempt;
    if (!query.exec()) {
        error = Database::userMessage(query.lastError());
        return result;
    }

    // Столбцы 0..11 задаёт общий SELECT в resultsFor(): сначала данные попытки,
    // затем по строке на каждый ответ; вопросы берём из JSONB (столбец 8).
    while (query.next()) {
        const qint64 attemptId = query.value(0).toLongLong();
        auto resultIndex = resultIndexes.find(attemptId);
        if (resultIndex == resultIndexes.end()) {
            std::vector<ExerciseSpec> questions;
            if (!readStoredQuestions(query.value(8), questions, error)) {
                return {};
            }
            StudentAssessmentResult attempt;
            attempt.testTitle = query.value(1).toString();
            attempt.studentName = query.value(2).toString();
            attempt.attemptNumber = query.value(3).toInt();
            attempt.score = query.value(4).toInt();
            attempt.questionCount = query.value(5).toInt();
            attempt.submittedAt = query.value(6).toDateTime();
            attempt.variantNumber = query.value(7).toInt();
            if (attempt.questionCount != static_cast<int>(questions.size())) {
                error = QStringLiteral("Не удалось загрузить подробности результата.");
                return {};
            }
            resultIndexes.emplace(attemptId, result.size());
            questionsByAttempt.emplace(attemptId, std::move(questions));
            result.push_back(std::move(attempt));
            resultIndex = resultIndexes.find(attemptId);
        }

        const int questionNumber = query.value(9).toInt();
        const std::vector<ExerciseSpec> &questions = questionsByAttempt.at(attemptId);
        if (questionNumber < 1 || questionNumber > static_cast<int>(questions.size())) {
            error = QStringLiteral("Не удалось загрузить подробности результата.");
            return {};
        }
        const ExerciseSpec &question =
            questions.at(static_cast<std::size_t>(questionNumber - 1));
        const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(question.type);
        if (!strategy) {
            error = QStringLiteral("В тесте найден неподдерживаемый тип задания.");
            return {};
        }
        AssessmentQuestionResult detail;
        detail.number = questionNumber;
        detail.statement = QString::fromUtf8(strategy->statement(question.data).c_str());
        detail.submittedAnswer = query.value(10).toString();
        detail.correct = query.value(11).toBool();
        result.at(resultIndex->second).questions.push_back(std::move(detail));
    }
    return result;
}

std::vector<AssessmentSummary> listTests(bool teacher, qint64 userId, QString &error)
{
    // Один общий SELECT: у преподавателя считаются все сдачи его тестов,
    // у студента — только его собственные попытки.
    const QString attemptsSql = teacher
        ? QStringLiteral("(SELECT COUNT(*) FROM assessment_attempt r "
                         "JOIN test_assignment a ON a.assignment_id = r.assignment_id "
                         "WHERE a.test_id = t.test_id)")
        : QStringLiteral("(SELECT COUNT(*) FROM test_assignment a "
                         "JOIN assessment_attempt r ON r.assignment_id = a.assignment_id "
                         "WHERE a.test_id = t.test_id AND a.student_id = ?)");
    const QString whereSql = teacher
        ? QStringLiteral("t.created_by = ? AND t.is_builtin = FALSE")
        : QStringLiteral("t.is_builtin = TRUE OR t.is_published = TRUE");
    const QString sql = QStringLiteral(
        "SELECT t.test_id, t.title, t.created_at, t.is_builtin, "
        "(SELECT COUNT(*) FROM assessment_variant v WHERE v.test_id = t.test_id), ") +
        attemptsSql + QStringLiteral(" FROM assessment_test t WHERE ") + whereSql +
        QStringLiteral(" ORDER BY t.created_at DESC, t.test_id DESC");

    std::vector<AssessmentSummary> result;
    QSqlQuery query(Database::instance().connection());
    if (!run(query, sql, {userId}, error)) {
        return result;
    }
    while (query.next()) {
        AssessmentSummary summary;
        summary.id = query.value(0).toLongLong();
        summary.title = query.value(1).toString();
        summary.createdAt = query.value(2).toDateTime();
        summary.builtIn = query.value(3).toBool();
        summary.variantCount = query.value(4).toInt();
        summary.attempts = query.value(5).toInt();
        result.push_back(std::move(summary));
    }
    return result;
}

std::vector<StudentAssessmentResult> resultsFor(bool teacher, qint64 userId, QString &error)
{
    const QString sql = QStringLiteral(
        "SELECT r.attempt_id, t.title, u.username, r.attempt_number, r.score, "
        "r.question_count, r.submitted_at, v.variant_number, v.questions, "
        "aa.question_number, aa.submitted_answer, aa.is_correct "
        "FROM assessment_attempt r "
        "JOIN test_assignment a ON a.assignment_id = r.assignment_id "
        "JOIN assessment_test t ON t.test_id = a.test_id "
        "JOIN assessment_variant v ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
        "JOIN app_user u ON u.user_id = a.student_id "
        "JOIN assessment_answer aa ON aa.attempt_id = r.attempt_id ") +
        (teacher
             ? QStringLiteral("WHERE t.created_by = ? AND t.is_builtin = FALSE "
                              "ORDER BY r.submitted_at DESC, t.title, u.username, "
                              "r.attempt_number, aa.question_number")
             : QStringLiteral("WHERE a.student_id = ? "
                              "ORDER BY r.submitted_at DESC, t.title, "
                              "r.attempt_number, aa.question_number"));

    QSqlQuery query(Database::instance().connection());
    if (!run(query, sql, {userId}, error)) {
        return {};
    }
    return readDetailedResults(query, error);
}

const QString assignmentSelectSql = QStringLiteral(
    "SELECT a.assignment_id, a.variant_id, v.variant_number "
    "FROM test_assignment a JOIN assessment_variant v "
    "ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
    "WHERE a.test_id = ? AND a.student_id = ? FOR UPDATE OF a");

} // namespace

bool AssessmentRepository::ensureBuiltInTests(QString &error) const
{
    error.clear();
    static const char *const types[] = {
        "euclid", "inverse", "modular_power", "euler_phi", "continued_fraction",
        "euclid", "inverse", "modular_power", "continued_fraction", "euclid"
    };
    for (int testNumber = 1; testNumber <= 10; ++testNumber) {
        const int level = (testNumber + 1) / 2;
        AssessmentDefinition definition;
        definition.title = QStringLiteral("Самопроверка %1 — уровень %2/5")
                               .arg(testNumber, 2, 10, QLatin1Char('0')).arg(level);
        AssessmentVariant variant;
        for (int question = 0; question < 10; ++question) {
            const std::string type = types[question];
            const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(type);
            if (!strategy) {
                error = QStringLiteral("Не удалось подготовить встроенные задания.");
                return false;
            }
            const std::uint32_t seed =
                static_cast<std::uint32_t>(20261214 + testNumber * 1009 + question * 97);
            ExerciseSpec spec{type, strategy->generate(level, seed)};
            std::string validationError;
            if (!strategy->validateData(spec.data, validationError)) {
                error = QStringLiteral("Не удалось подготовить встроенные задания.");
                return false;
            }
            variant.questions.push_back(std::move(spec));
        }
        definition.variants.push_back(std::move(variant));
        if (!validateDefinition(definition, error)) {
            return false;
        }

        QSqlDatabase database = Database::instance().connection();
        if (!database.transaction()) {
            error = Database::userMessage(database.lastError());
            return false;
        }
        const QString builtInKey = QStringLiteral("self-check-%1")
                                       .arg(testNumber, 2, 10, QLatin1Char('0'));
        QSqlQuery titleQuery(database);
        if (!run(titleQuery,
                 QStringLiteral("UPDATE assessment_test SET title = ? WHERE builtin_key = ?"),
                 {definition.title, builtInKey}, error)) {
            return cancel(database);
        }
        if (!insertDefinition(database, definition, 0, builtInKey, true, error)) {
            return false;
        }
        if (!database.commit()) {
            error = Database::userMessage(database.lastError());
            database.rollback();
            return false;
        }
    }
    return true;
}

std::vector<AssessmentSummary> AssessmentRepository::listForStudent(qint64 studentId,
                                                                    QString &error) const
{
    error.clear();
    return listTests(false, studentId, error);
}

std::vector<AssessmentSummary> AssessmentRepository::listForTeacher(qint64 teacherId,
                                                                    QString &error) const
{
    error.clear();
    return listTests(true, teacherId, error);
}

bool AssessmentRepository::createPublished(qint64 teacherId,
                                           const AssessmentDefinition &definition,
                                           QString &error) const
{
    error.clear();
    if (!validateDefinition(definition, error)) {
        return false;
    }
    QSqlDatabase database = Database::instance().connection();
    if (!database.transaction()) {
        error = Database::userMessage(database.lastError());
        return false;
    }
    if (!insertDefinition(database, definition, teacherId, QString(), true, error)) {
        return false;
    }
    if (!database.commit()) {
        error = Database::userMessage(database.lastError());
        database.rollback();
        return false;
    }
    return true;
}

bool AssessmentRepository::start(qint64 studentId, qint64 testId,
                                 TestSession &session, QString &error) const
{
    error.clear();
    QSqlDatabase database = Database::instance().connection();
    if (!database.transaction()) {
        error = Database::userMessage(database.lastError());
        return false;
    }

    QSqlQuery testQuery(database);
    if (!run(testQuery,
             QStringLiteral("SELECT title, is_builtin, is_published FROM assessment_test "
                            "WHERE test_id = ? FOR UPDATE"),
             {testId}, error)) {
        return cancel(database);
    }
    if (!testQuery.next()) {
        cancel(database);
        error = QStringLiteral("Тест не найден или недоступен.");
        return false;
    }
    const QString title = testQuery.value(0).toString();
    const bool builtIn = testQuery.value(1).toBool();
    const bool published = testQuery.value(2).toBool();
    testQuery.finish();
    if (!builtIn && !published) {
        cancel(database);
        error = QStringLiteral("Тест ещё не опубликован.");
        return false;
    }

    // FOR UPDATE OF a блокирует назначение, пока идёт выборка варианта:
    // два студента, стартующие одновременно, не получат один вариант.
    qint64 assignmentId = 0;
    qint64 variantId = 0;
    int variantNumber = 0;
    QSqlQuery assignmentQuery(database);
    if (!run(assignmentQuery, assignmentSelectSql, {testId, studentId}, error)) {
        return cancel(database);
    }
    if (assignmentQuery.next()) {
        assignmentId = assignmentQuery.value(0).toLongLong();
        variantId = assignmentQuery.value(1).toLongLong();
        variantNumber = assignmentQuery.value(2).toInt();
    }
    assignmentQuery.finish();

    if (assignmentId == 0) {
        QSqlQuery variantQuery(database);
        if (!run(variantQuery,
                 QStringLiteral("SELECT v.variant_id, v.variant_number, COUNT(a.assignment_id) "
                                "FROM assessment_variant v LEFT JOIN test_assignment a "
                                "ON a.test_id = v.test_id AND a.variant_id = v.variant_id "
                                "WHERE v.test_id = ? GROUP BY v.variant_id, v.variant_number "
                                "ORDER BY v.variant_number"),
                 {testId}, error)) {
            return cancel(database);
        }
        std::vector<qint64> variantIds;
        std::vector<int> variantNumbers;
        std::vector<int> assignmentCounts;
        while (variantQuery.next()) {
            variantIds.push_back(variantQuery.value(0).toLongLong());
            variantNumbers.push_back(variantQuery.value(1).toInt());
            assignmentCounts.push_back(variantQuery.value(2).toInt());
        }
        variantQuery.finish();
        const std::size_t selectedVariant =
            AssessmentVariantSelection::nextVariantIndex(assignmentCounts);
        if (selectedVariant >= variantIds.size()) {
            cancel(database);
            error = QStringLiteral("У теста пока нет доступных вариантов.");
            return false;
        }
        variantId = variantIds[selectedVariant];
        variantNumber = variantNumbers[selectedVariant];

        // ON CONFLICT DO NOTHING на случай параллельной вставки того же назначения;
        // если строка уже появилась, перечитываем её под блокировкой ниже.
        QSqlQuery insertAssignment(database);
        if (!run(insertAssignment,
                 QStringLiteral("INSERT INTO test_assignment (test_id, student_id, variant_id) "
                                "VALUES (?, ?, ?) ON CONFLICT (test_id, student_id) DO NOTHING "
                                "RETURNING assignment_id, variant_id"),
                 {testId, studentId, variantId}, error)) {
            return cancel(database);
        }
        if (insertAssignment.next()) {
            assignmentId = insertAssignment.value(0).toLongLong();
            variantId = insertAssignment.value(1).toLongLong();
        }
        insertAssignment.finish();
        if (assignmentId == 0) {
            QSqlQuery existing(database);
            if (!runRow(existing, assignmentSelectSql, {testId, studentId}, error)) {
                return cancel(database);
            }
            assignmentId = existing.value(0).toLongLong();
            variantId = existing.value(1).toLongLong();
            variantNumber = existing.value(2).toInt();
            existing.finish();
        }
    }

    QSqlQuery countQuery(database);
    if (!runRow(countQuery,
                QStringLiteral("SELECT COUNT(*) FROM assessment_attempt WHERE assignment_id = ?"),
                {assignmentId}, error)) {
        return cancel(database);
    }
    const int attemptCount = countQuery.value(0).toInt();
    countQuery.finish();
    if (!builtIn && attemptCount > 0) {
        cancel(database);
        error = QStringLiteral("Назначенный тест уже сдан; повторная попытка недоступна.");
        return false;
    }

    QSqlQuery questionsQuery(database);
    if (!runRow(questionsQuery,
                QStringLiteral("SELECT questions FROM assessment_variant "
                               "WHERE test_id = ? AND variant_id = ?"),
                {testId, variantId}, error)) {
        return cancel(database);
    }
    std::vector<ExerciseSpec> questions;
    if (!readStoredQuestions(questionsQuery.value(0), questions, error)) {
        return cancel(database);
    }
    questionsQuery.finish();
    if (!database.commit()) {
        error = Database::userMessage(database.lastError());
        database.rollback();
        return false;
    }

    session.testId = testId;
    session.assignmentId = assignmentId;
    session.title = title;
    session.builtIn = builtIn;
    session.attemptNumber = attemptCount + 1;
    session.variantNumber = variantNumber;
    session.questions = std::move(questions);
    return true;
}

bool AssessmentRepository::submit(qint64 studentId, const TestSession &session,
                                  const std::vector<QString> &answers, AssessmentResult &result,
                                  QString &error) const
{
    error.clear();
    if (session.assignmentId <= 0 || answers.size() != session.questions.size() ||
        answers.empty()) {
        error = QStringLiteral("Невозможно отправить ответ: данные теста повреждены.");
        return false;
    }
    QSqlDatabase database = Database::instance().connection();
    if (!database.transaction()) {
        error = Database::userMessage(database.lastError());
        return false;
    }

    // Перечитываем условия из БД под блокировкой, а не доверяем сессии клиента.
    QSqlQuery assignmentQuery(database);
    if (!runRow(assignmentQuery,
                QStringLiteral("SELECT a.test_id, t.is_builtin, v.questions "
                               "FROM test_assignment a "
                               "JOIN assessment_test t ON t.test_id = a.test_id "
                               "JOIN assessment_variant v "
                               "ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
                               "WHERE a.assignment_id = ? AND a.test_id = ? AND a.student_id = ? "
                               "FOR UPDATE OF a"),
                {session.assignmentId, session.testId, studentId}, error)) {
        return cancel(database);
    }
    const bool builtIn = assignmentQuery.value(1).toBool();
    std::vector<ExerciseSpec> storedQuestions;
    if (!readStoredQuestions(assignmentQuery.value(2), storedQuestions, error)) {
        return cancel(database);
    }
    assignmentQuery.finish();
    if (storedQuestions.size() != answers.size()) {
        cancel(database);
        error = QStringLiteral("Количество ответов не совпадает с количеством заданий.");
        return false;
    }

    QSqlQuery countQuery(database);
    if (!runRow(countQuery,
                QStringLiteral("SELECT COUNT(*) FROM assessment_attempt WHERE assignment_id = ?"),
                {session.assignmentId}, error)) {
        return cancel(database);
    }
    const int attemptNumber = countQuery.value(0).toInt() + 1;
    countQuery.finish();
    if (!builtIn && attemptNumber > 1) {
        cancel(database);
        error = QStringLiteral("Назначенный тест уже сдан; повторная попытка недоступна.");
        return false;
    }

    std::vector<bool> correctness;
    correctness.reserve(storedQuestions.size());
    std::vector<AssessmentQuestionResult> questionResults;
    questionResults.reserve(storedQuestions.size());
    int score = 0;
    for (std::size_t index = 0; index < storedQuestions.size(); ++index) {
        const ExerciseSpec &question = storedQuestions[index];
        const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(question.type);
        if (!strategy) {
            cancel(database);
            error = QStringLiteral("Тест содержит неподдерживаемый тип задания.");
            return false;
        }
        const ExerciseCheck checked =
            strategy->check(question.data, answers[index].trimmed().toStdString());
        const bool correct = checked.valid && checked.correct;
        correctness.push_back(correct);
        AssessmentQuestionResult detail;
        detail.number = static_cast<int>(index + 1);
        detail.statement = QString::fromUtf8(strategy->statement(question.data).c_str());
        detail.submittedAnswer = answers[index].left(500).trimmed();
        detail.correct = correct;
        questionResults.push_back(std::move(detail));
        if (correct) {
            ++score;
        }
    }

    QSqlQuery insertAttempt(database);
    if (!runRow(insertAttempt,
                QStringLiteral("INSERT INTO assessment_attempt "
                               "(assignment_id, attempt_number, score, question_count) "
                               "VALUES (?, ?, ?, ?) RETURNING attempt_id, submitted_at"),
                {session.assignmentId, attemptNumber, score,
                 static_cast<int>(storedQuestions.size())}, error)) {
        return cancel(database);
    }
    const qint64 attemptId = insertAttempt.value(0).toLongLong();
    const QDateTime submittedAt = insertAttempt.value(1).toDateTime();
    insertAttempt.finish();

    for (std::size_t index = 0; index < answers.size(); ++index) {
        QSqlQuery insertAnswer(database);
        if (!run(insertAnswer,
                 QStringLiteral("INSERT INTO assessment_answer "
                                "(attempt_id, question_number, submitted_answer, is_correct) "
                                "VALUES (?, ?, ?, ?)"),
                 {attemptId, static_cast<int>(index + 1),
                  answers[index].left(500).trimmed(),
                  static_cast<bool>(correctness[index])}, error)) {
            return cancel(database);
        }
    }
    if (!database.commit()) {
        error = Database::userMessage(database.lastError());
        database.rollback();
        return false;
    }
    result.score = score;
    result.questionCount = static_cast<int>(storedQuestions.size());
    result.attemptNumber = attemptNumber;
    result.variantNumber = session.variantNumber;
    result.submittedAt = submittedAt;
    result.questions = std::move(questionResults);
    return true;
}

std::vector<StudentAssessmentResult> AssessmentRepository::resultsForTeacher(qint64 teacherId,
                                                                             QString &error) const
{
    error.clear();
    return resultsFor(true, teacherId, error);
}

std::vector<StudentAssessmentResult> AssessmentRepository::resultsForStudent(qint64 studentId,
                                                                             QString &error) const
{
    error.clear();
    return resultsFor(false, studentId, error);
}
