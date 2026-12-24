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

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>

using namespace std;

namespace {

QString sqlFailure(const QSqlError &cause)
{
    return Database::userMessage(cause);
}

bool beginTransaction(QSqlDatabase &database, QString &error)
{
    if (database.transaction()) {
        return true;
    }
    error = sqlFailure(database.lastError());
    return false;
}

bool rollbackWithError(QSqlDatabase &database, const QSqlError &cause, QString &error)
{
    database.rollback();
    error = sqlFailure(cause);
    return false;
}

bool commitTransaction(QSqlDatabase &database, QString &error)
{
    if (database.commit()) {
        return true;
    }
    error = sqlFailure(database.lastError());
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

QJsonArray questionsToJson(const vector<ExerciseSpec> &questions)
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

bool questionsFromJson(const QJsonArray &array, vector<ExerciseSpec> &questions,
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
        const string type = item.value(QStringLiteral("type")).toString().toStdString();
        const QJsonValue dataValue = item.value(QStringLiteral("data"));
        const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(type);
        if (!strategy || !dataValue.isObject()) {
            error = QStringLiteral("Тест содержит неизвестный тип задания или повреждённые данные.");
            return false;
        }
        ExerciseSpec question{type, dataFromJson(dataValue.toObject())};
        string validationError;
        if (!strategy->validateData(question.data, validationError)) {
            error = QStringLiteral("Некорректное условие задания: %1")
                        .arg(QString::fromUtf8(validationError.c_str()));
            return false;
        }
        questions.push_back(move(question));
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
    set<QByteArray> variantFingerprints;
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
            string validationError;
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
    QSqlQuery testQuery(database);
    if (builtInKey.isEmpty()) {
        if (!testQuery.prepare(QStringLiteral(
                "INSERT INTO assessment_test (title, created_by, is_builtin, is_published) "
                "VALUES (?, ?, FALSE, ?) RETURNING test_id"))) {
            return rollbackWithError(database, testQuery.lastError(), error);
        }
        testQuery.addBindValue(definition.title.trimmed());
        testQuery.addBindValue(teacherId);
        testQuery.addBindValue(publish);
    } else {
        if (!testQuery.prepare(QStringLiteral(
                "INSERT INTO assessment_test (title, created_at, is_builtin, builtin_key, is_published) "
                "VALUES (?, CURRENT_TIMESTAMP, TRUE, ?, TRUE) "
                "ON CONFLICT (builtin_key) DO NOTHING RETURNING test_id"))) {
            return rollbackWithError(database, testQuery.lastError(), error);
        }
        testQuery.addBindValue(definition.title.trimmed());
        testQuery.addBindValue(builtInKey);
    }
    if (!testQuery.exec()) {
        return rollbackWithError(database, testQuery.lastError(), error);
    }
    if (!testQuery.next()) {
        testQuery.finish();
        return true;
    }
    const qint64 testId = testQuery.value(0).toLongLong();
    testQuery.finish();

    int variantNumber = 1;
    for (const AssessmentVariant &variant : definition.variants) {
        QSqlQuery variantQuery(database);
        if (!variantQuery.prepare(QStringLiteral(
                "INSERT INTO assessment_variant (test_id, variant_number, questions) "
                "VALUES (?, ?, CAST(? AS jsonb))"))) {
            return rollbackWithError(database, variantQuery.lastError(), error);
        }
        variantQuery.addBindValue(testId);
        variantQuery.addBindValue(variantNumber++);
        variantQuery.addBindValue(QString::fromUtf8(
            QJsonDocument(questionsToJson(variant.questions)).toJson(QJsonDocument::Compact)));
        if (!variantQuery.exec()) {
            return rollbackWithError(database, variantQuery.lastError(), error);
        }
    }
    return true;
}

bool readStoredQuestions(const QVariant &value, vector<ExerciseSpec> &questions,
                         QString &error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(value.toString().toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        error = QStringLiteral("Не удалось открыть вариант теста. Обратитесь к преподавателю.");
        return false;
    }
    return questionsFromJson(document.array(), questions, error);
}

vector<StudentAssessmentResult> readDetailedResults(QSqlQuery &query, QString &error)
{
    vector<StudentAssessmentResult> result;
    map<qint64, std::size_t> resultIndexes;
    map<qint64, vector<ExerciseSpec>> questionsByAttempt;
    if (!query.exec()) {
        error = sqlFailure(query.lastError());
        return result;
    }

    while (query.next()) {
        const qint64 attemptId = query.value(0).toLongLong();
        auto resultIndex = resultIndexes.find(attemptId);
        if (resultIndex == resultIndexes.end()) {
            vector<ExerciseSpec> questions;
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
            questionsByAttempt.emplace(attemptId, move(questions));
            result.push_back(move(attempt));
            resultIndex = resultIndexes.find(attemptId);
        }

        const int questionNumber = query.value(9).toInt();
        const vector<ExerciseSpec> &questions = questionsByAttempt.at(attemptId);
        if (questionNumber < 1 || questionNumber > static_cast<int>(questions.size())) {
            error = QStringLiteral("Не удалось загрузить подробности результата.");
            return {};
        }
        const ExerciseSpec &question = questions.at(static_cast<std::size_t>(questionNumber - 1));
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
        result.at(resultIndex->second).questions.push_back(move(detail));
    }
    return result;
}

}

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
            const string type = types[question];
            const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(type);
            if (!strategy) {
                error = QStringLiteral("Не удалось подготовить встроенные задания.");
                return false;
            }
            const std::uint32_t seed = static_cast<std::uint32_t>(20261214 + testNumber * 1009 + question * 97);
            ExerciseSpec spec{type, strategy->generate(level, seed)};
            string validationError;
            if (!strategy->validateData(spec.data, validationError)) {
                error = QStringLiteral("Не удалось подготовить встроенные задания.");
                return false;
            }
            variant.questions.push_back(move(spec));
        }
        definition.variants.push_back(move(variant));
        if (!validateDefinition(definition, error)) {
            return false;
        }
        QSqlDatabase database = Database::instance().connection();
        if (!beginTransaction(database, error)) {
            return false;
        }
        const QString builtInKey = QStringLiteral("self-check-%1")
                                       .arg(testNumber, 2, 10, QLatin1Char('0'));
        QSqlQuery titleQuery(database);
        if (!titleQuery.prepare(QStringLiteral(
                "UPDATE assessment_test SET title = ? WHERE builtin_key = ?"))) {
            return rollbackWithError(database, titleQuery.lastError(), error);
        }
        titleQuery.addBindValue(definition.title);
        titleQuery.addBindValue(builtInKey);
        if (!titleQuery.exec()) {
            return rollbackWithError(database, titleQuery.lastError(), error);
        }
        if (!insertDefinition(database, definition, 0, builtInKey, true, error)) {
            return false;
        }
        if (!commitTransaction(database, error)) {
            return false;
        }
    }
    return true;
}

vector<AssessmentSummary> AssessmentRepository::listForStudent(qint64 studentId,
                                                                QString &error) const
{
    error.clear();
    vector<AssessmentSummary> result;
    QSqlQuery query(Database::instance().connection());
    if (!query.prepare(QStringLiteral(
            "SELECT t.test_id, t.title, t.created_at, t.is_builtin, "
            "(SELECT COUNT(*) FROM assessment_variant v WHERE v.test_id = t.test_id), "
            "(SELECT COUNT(*) FROM test_assignment a JOIN assessment_attempt r "
            "ON r.assignment_id = a.assignment_id WHERE a.test_id = t.test_id AND a.student_id = ?) "
            "FROM assessment_test t WHERE t.is_builtin = TRUE OR t.is_published = TRUE "
            "ORDER BY t.created_at DESC, t.test_id DESC"))) {
        error = sqlFailure(query.lastError());
        return result;
    }
    query.addBindValue(studentId);
    if (!query.exec()) {
        error = sqlFailure(query.lastError());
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
        result.push_back(move(summary));
    }
    return result;
}

vector<AssessmentSummary> AssessmentRepository::listForTeacher(qint64 teacherId,
                                                                QString &error) const
{
    error.clear();
    vector<AssessmentSummary> result;
    QSqlQuery query(Database::instance().connection());
    if (!query.prepare(QStringLiteral(
            "SELECT t.test_id, t.title, t.created_at, t.is_builtin, "
            "(SELECT COUNT(*) FROM assessment_variant v WHERE v.test_id = t.test_id), "
            "(SELECT COUNT(*) FROM assessment_attempt r JOIN test_assignment a "
            "ON a.assignment_id = r.assignment_id WHERE a.test_id = t.test_id) "
            "FROM assessment_test t WHERE t.created_by = ? AND t.is_builtin = FALSE "
            "ORDER BY t.created_at DESC, t.test_id DESC"))) {
        error = sqlFailure(query.lastError());
        return result;
    }
    query.addBindValue(teacherId);
    if (!query.exec()) {
        error = sqlFailure(query.lastError());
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
        result.push_back(move(summary));
    }
    return result;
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
    if (!beginTransaction(database, error)) {
        return false;
    }
    if (!insertDefinition(database, definition, teacherId, QString(), true, error)) {
        return false;
    }
    return commitTransaction(database, error);
}

bool AssessmentRepository::start(qint64 studentId, qint64 testId,
                                 TestSession &session, QString &error) const
{
    error.clear();
    QSqlDatabase database = Database::instance().connection();
    if (!beginTransaction(database, error)) {
        return false;
    }
    QSqlQuery testQuery(database);
    if (!testQuery.prepare(QStringLiteral(
            "SELECT title, is_builtin, is_published FROM assessment_test "
            "WHERE test_id = ? FOR UPDATE"))) {
        return rollbackWithError(database, testQuery.lastError(), error);
    }
    testQuery.addBindValue(testId);
    if (!testQuery.exec() || !testQuery.next()) {
        if (testQuery.lastError().isValid()) {
            return rollbackWithError(database, testQuery.lastError(), error);
        }
        database.rollback();
        error = QStringLiteral("Тест не найден или недоступен.");
        return false;
    }
    const QString title = testQuery.value(0).toString();
    const bool builtIn = testQuery.value(1).toBool();
    const bool published = testQuery.value(2).toBool();
    testQuery.finish();
    if (!builtIn && !published) {
        database.rollback();
        error = QStringLiteral("Тест ещё не опубликован.");
        return false;
    }

    qint64 assignmentId = 0;
    qint64 variantId = 0;
    int variantNumber = 0;
    QSqlQuery assignmentQuery(database);
    if (!assignmentQuery.prepare(QStringLiteral(
            "SELECT a.assignment_id, a.variant_id, v.variant_number "
            "FROM test_assignment a JOIN assessment_variant v "
            "ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
            "WHERE a.test_id = ? AND a.student_id = ? FOR UPDATE OF a"))) {
        return rollbackWithError(database, assignmentQuery.lastError(), error);
    }
    assignmentQuery.addBindValue(testId);
    assignmentQuery.addBindValue(studentId);
    if (!assignmentQuery.exec()) {
        return rollbackWithError(database, assignmentQuery.lastError(), error);
    }
    if (assignmentQuery.next()) {
        assignmentId = assignmentQuery.value(0).toLongLong();
        variantId = assignmentQuery.value(1).toLongLong();
        variantNumber = assignmentQuery.value(2).toInt();
    }
    assignmentQuery.finish();

    if (assignmentId == 0) {
        QSqlQuery variantQuery(database);
        if (!variantQuery.prepare(QStringLiteral(
                "SELECT v.variant_id, v.variant_number, COUNT(a.assignment_id) "
                "FROM assessment_variant v LEFT JOIN test_assignment a "
                "ON a.test_id = v.test_id AND a.variant_id = v.variant_id "
                "WHERE v.test_id = ? GROUP BY v.variant_id, v.variant_number "
                "ORDER BY v.variant_number"))) {
            return rollbackWithError(database, variantQuery.lastError(), error);
        }
        variantQuery.addBindValue(testId);
        if (!variantQuery.exec()) {
            return rollbackWithError(database, variantQuery.lastError(), error);
        }
        vector<qint64> variantIds;
        vector<int> variantNumbers;
        vector<int> assignmentCounts;
        while (variantQuery.next()) {
            variantIds.push_back(variantQuery.value(0).toLongLong());
            variantNumbers.push_back(variantQuery.value(1).toInt());
            assignmentCounts.push_back(variantQuery.value(2).toInt());
        }
        variantQuery.finish();
        const std::size_t selectedVariant =
            AssessmentVariantSelection::nextVariantIndex(assignmentCounts);
        if (selectedVariant >= variantIds.size()) {
            database.rollback();
            error = QStringLiteral("У теста пока нет доступных вариантов.");
            return false;
        }
        variantId = variantIds[selectedVariant];
        variantNumber = variantNumbers[selectedVariant];

        QSqlQuery insertAssignment(database);
        if (!insertAssignment.prepare(QStringLiteral(
                "INSERT INTO test_assignment (test_id, student_id, variant_id) "
                "VALUES (?, ?, ?) ON CONFLICT (test_id, student_id) DO NOTHING "
                "RETURNING assignment_id, variant_id"))) {
            return rollbackWithError(database, insertAssignment.lastError(), error);
        }
        insertAssignment.addBindValue(testId);
        insertAssignment.addBindValue(studentId);
        insertAssignment.addBindValue(variantId);
        if (!insertAssignment.exec()) {
            return rollbackWithError(database, insertAssignment.lastError(), error);
        }
        if (insertAssignment.next()) {
            assignmentId = insertAssignment.value(0).toLongLong();
            variantId = insertAssignment.value(1).toLongLong();
        }
        insertAssignment.finish();
        if (assignmentId == 0) {
            QSqlQuery existing(database);
            if (!existing.prepare(QStringLiteral(
                    "SELECT a.assignment_id, a.variant_id, v.variant_number "
                    "FROM test_assignment a JOIN assessment_variant v "
                    "ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
                    "WHERE a.test_id = ? AND a.student_id = ? FOR UPDATE OF a"))) {
                return rollbackWithError(database, existing.lastError(), error);
            }
            existing.addBindValue(testId);
            existing.addBindValue(studentId);
            if (!existing.exec() || !existing.next()) {
                return rollbackWithError(database, existing.lastError(), error);
            }
            assignmentId = existing.value(0).toLongLong();
            variantId = existing.value(1).toLongLong();
            variantNumber = existing.value(2).toInt();
            existing.finish();
        }
    }

    QSqlQuery countQuery(database);
    if (!countQuery.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM assessment_attempt WHERE assignment_id = ?"))) {
        return rollbackWithError(database, countQuery.lastError(), error);
    }
    countQuery.addBindValue(assignmentId);
    if (!countQuery.exec() || !countQuery.next()) {
        return rollbackWithError(database, countQuery.lastError(), error);
    }
    const int attemptCount = countQuery.value(0).toInt();
    countQuery.finish();
    if (!builtIn && attemptCount > 0) {
        database.rollback();
        error = QStringLiteral("Назначенный тест уже сдан; повторная попытка недоступна.");
        return false;
    }

    QSqlQuery questionsQuery(database);
    if (!questionsQuery.prepare(QStringLiteral(
            "SELECT questions FROM assessment_variant WHERE test_id = ? AND variant_id = ?"))) {
        return rollbackWithError(database, questionsQuery.lastError(), error);
    }
    questionsQuery.addBindValue(testId);
    questionsQuery.addBindValue(variantId);
    if (!questionsQuery.exec() || !questionsQuery.next()) {
        return rollbackWithError(database, questionsQuery.lastError(), error);
    }
    vector<ExerciseSpec> questions;
    if (!readStoredQuestions(questionsQuery.value(0), questions, error)) {
        database.rollback();
        return false;
    }
    questionsQuery.finish();
    if (!commitTransaction(database, error)) {
        return false;
    }

    session.testId = testId;
    session.assignmentId = assignmentId;
    session.title = title;
    session.builtIn = builtIn;
    session.attemptNumber = attemptCount + 1;
    session.variantNumber = variantNumber;
    session.questions = move(questions);
    return true;
}

bool AssessmentRepository::submit(qint64 studentId, const TestSession &session,
                                  const vector<QString> &answers, AssessmentResult &result,
                                  QString &error) const
{
    error.clear();
    if (session.assignmentId <= 0 || answers.size() != session.questions.size() ||
        answers.empty()) {
        error = QStringLiteral("Невозможно отправить ответ: данные теста повреждены.");
        return false;
    }
    QSqlDatabase database = Database::instance().connection();
    if (!beginTransaction(database, error)) {
        return false;
    }
    QSqlQuery assignmentQuery(database);
    if (!assignmentQuery.prepare(QStringLiteral(
            "SELECT a.test_id, t.is_builtin, v.questions "
            "FROM test_assignment a "
            "JOIN assessment_test t ON t.test_id = a.test_id "
            "JOIN assessment_variant v ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
            "WHERE a.assignment_id = ? AND a.test_id = ? AND a.student_id = ? FOR UPDATE OF a"))) {
        return rollbackWithError(database, assignmentQuery.lastError(), error);
    }
    assignmentQuery.addBindValue(session.assignmentId);
    assignmentQuery.addBindValue(session.testId);
    assignmentQuery.addBindValue(studentId);
    if (!assignmentQuery.exec() || !assignmentQuery.next()) {
        return rollbackWithError(database, assignmentQuery.lastError(), error);
    }
    const bool builtIn = assignmentQuery.value(1).toBool();
    vector<ExerciseSpec> storedQuestions;
    if (!readStoredQuestions(assignmentQuery.value(2), storedQuestions, error)) {
        database.rollback();
        return false;
    }
    assignmentQuery.finish();
    if (storedQuestions.size() != answers.size()) {
        database.rollback();
        error = QStringLiteral("Количество ответов не совпадает с количеством заданий.");
        return false;
    }

    QSqlQuery countQuery(database);
    if (!countQuery.prepare(QStringLiteral(
            "SELECT COUNT(*) FROM assessment_attempt WHERE assignment_id = ?"))) {
        return rollbackWithError(database, countQuery.lastError(), error);
    }
    countQuery.addBindValue(session.assignmentId);
    if (!countQuery.exec() || !countQuery.next()) {
        return rollbackWithError(database, countQuery.lastError(), error);
    }
    const int attemptNumber = countQuery.value(0).toInt() + 1;
    countQuery.finish();
    if (!builtIn && attemptNumber > 1) {
        database.rollback();
        error = QStringLiteral("Назначенный тест уже сдан; повторная попытка недоступна.");
        return false;
    }

    vector<bool> correctness;
    correctness.reserve(storedQuestions.size());
    vector<AssessmentQuestionResult> questionResults;
    questionResults.reserve(storedQuestions.size());
    int score = 0;
    for (std::size_t index = 0; index < storedQuestions.size(); ++index) {
        const ExerciseSpec &question = storedQuestions[index];
        const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(question.type);
        if (!strategy) {
            database.rollback();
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
        questionResults.push_back(move(detail));
        if (correct) {
            ++score;
        }
    }

    QSqlQuery insertAttempt(database);
    if (!insertAttempt.prepare(QStringLiteral(
            "INSERT INTO assessment_attempt (assignment_id, attempt_number, score, question_count) "
            "VALUES (?, ?, ?, ?) RETURNING attempt_id, submitted_at"))) {
        return rollbackWithError(database, insertAttempt.lastError(), error);
    }
    insertAttempt.addBindValue(session.assignmentId);
    insertAttempt.addBindValue(attemptNumber);
    insertAttempt.addBindValue(score);
    insertAttempt.addBindValue(static_cast<int>(storedQuestions.size()));
    if (!insertAttempt.exec() || !insertAttempt.next()) {
        return rollbackWithError(database, insertAttempt.lastError(), error);
    }
    const qint64 attemptId = insertAttempt.value(0).toLongLong();
    const QDateTime submittedAt = insertAttempt.value(1).toDateTime();
    insertAttempt.finish();

    for (std::size_t index = 0; index < answers.size(); ++index) {
        QSqlQuery insertAnswer(database);
        if (!insertAnswer.prepare(QStringLiteral(
                "INSERT INTO assessment_answer (attempt_id, question_number, submitted_answer, is_correct) "
                "VALUES (?, ?, ?, ?)"))) {
            return rollbackWithError(database, insertAnswer.lastError(), error);
        }
        insertAnswer.addBindValue(attemptId);
        insertAnswer.addBindValue(static_cast<int>(index + 1));
        insertAnswer.addBindValue(answers[index].left(500).trimmed());
        insertAnswer.addBindValue(static_cast<bool>(correctness[index]));
        if (!insertAnswer.exec()) {
            return rollbackWithError(database, insertAnswer.lastError(), error);
        }
    }
    if (!commitTransaction(database, error)) {
        return false;
    }
    result.score = score;
    result.questionCount = static_cast<int>(storedQuestions.size());
    result.attemptNumber = attemptNumber;
    result.variantNumber = session.variantNumber;
    result.submittedAt = submittedAt;
    result.questions = move(questionResults);
    return true;
}

vector<StudentAssessmentResult> AssessmentRepository::resultsForTeacher(qint64 teacherId,
                                                                         QString &error) const
{
    error.clear();
    QSqlQuery query(Database::instance().connection());
    if (!query.prepare(QStringLiteral(
            "SELECT r.attempt_id, t.title, u.username, r.attempt_number, r.score, "
            "r.question_count, r.submitted_at, v.variant_number, v.questions, "
            "aa.question_number, aa.submitted_answer, aa.is_correct "
            "FROM assessment_attempt r "
            "JOIN test_assignment a ON a.assignment_id = r.assignment_id "
            "JOIN assessment_test t ON t.test_id = a.test_id "
            "JOIN assessment_variant v ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
            "JOIN app_user u ON u.user_id = a.student_id "
            "JOIN assessment_answer aa ON aa.attempt_id = r.attempt_id "
            "WHERE t.created_by = ? AND t.is_builtin = FALSE "
            "ORDER BY r.submitted_at DESC, t.title, u.username, r.attempt_number, "
            "aa.question_number"))) {
        error = sqlFailure(query.lastError());
        return {};
    }
    query.addBindValue(teacherId);
    return readDetailedResults(query, error);
}

vector<StudentAssessmentResult> AssessmentRepository::resultsForStudent(qint64 studentId,
                                                                         QString &error) const
{
    error.clear();
    QSqlQuery query(Database::instance().connection());
    if (!query.prepare(QStringLiteral(
            "SELECT r.attempt_id, t.title, u.username, r.attempt_number, r.score, "
            "r.question_count, r.submitted_at, v.variant_number, v.questions, "
            "aa.question_number, aa.submitted_answer, aa.is_correct "
            "FROM assessment_attempt r "
            "JOIN test_assignment a ON a.assignment_id = r.assignment_id "
            "JOIN assessment_test t ON t.test_id = a.test_id "
            "JOIN assessment_variant v ON v.test_id = a.test_id AND v.variant_id = a.variant_id "
            "JOIN app_user u ON u.user_id = a.student_id "
            "JOIN assessment_answer aa ON aa.attempt_id = r.attempt_id "
            "WHERE a.student_id = ? "
            "ORDER BY r.submitted_at DESC, t.title, r.attempt_number, aa.question_number"))) {
        error = sqlFailure(query.lastError());
        return {};
    }
    query.addBindValue(studentId);
    return readDetailedResults(query, error);
}
