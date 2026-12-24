#include "authservice.h"

#include "connectionsettings.h"
#include "database.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariantList>

#include <optional>

using namespace std;

namespace {
constexpr int saltLength = 16;
constexpr int hashLength = 32;
constexpr int pbkdf2Iterations = 210'000;
constexpr int minimumIterations = 100'000;
constexpr int maximumIterations = 1'000'000;

QByteArray hmacSha256(const QByteArray &key, const QByteArray &message)
{
    return QMessageAuthenticationCode::hash(message, key, QCryptographicHash::Sha256);
}

// PBKDF2-HMAC-SHA256: один блок длиной 32 байта, получаемый цепочкой
// U1 = HMAC(key, salt || INT(1)), Ui = HMAC(key, U(i-1)) и XOR всех Ui.
// Храним в PostgreSQL (BYTEA) только соль и итоговый хеш, не сам пароль.
QByteArray derivePassword(const QString &password, const QByteArray &salt, int iterations)
{
    const QByteArray key = password.toUtf8();
    QByteArray block = salt + QByteArray(3, '\0') + QByteArray(1, '\1');

    QByteArray u = hmacSha256(key, block);
    QByteArray result = u;
    for (int iteration = 1; iteration < iterations; ++iteration) {
        u = hmacSha256(key, u);
        for (int byte = 0; byte < result.size(); ++byte) {
            unsigned char resultByte = static_cast<unsigned char>(result.at(byte));
            unsigned char uByte = static_cast<unsigned char>(u.at(byte));
            result[byte] = static_cast<char>(resultByte ^ uByte);
        }
    }
    return result.left(hashLength);
}

QByteArray makeSalt()
{
    QByteArray salt;
    salt.reserve(saltLength);
    while (salt.size() < saltLength) {
        quint32 randomWord = QRandomGenerator::system()->generate();
        // Из одного 32-битного слова берём четыре байта по очереди.
        for (int byte = 0; byte < 4; ++byte) {
            int oneByte = randomWord % 256;
            salt.append(static_cast<char>(oneByte));
            randomWord = randomWord / 256;
        }
    }
    return salt;
}

// Сравниваем все байты, а не выходим на первом расхождении, чтобы время проверки
// не зависело от того, сколько байт пароля совпало.
bool constantTimeEqual(const QByteArray &left, const QByteArray &right)
{
    if (left.size() != right.size()) {
        return false;
    }
    unsigned char difference = 0;
    for (int i = 0; i < left.size(); ++i) {
        unsigned char leftByte = static_cast<unsigned char>(left.at(i));
        unsigned char rightByte = static_cast<unsigned char>(right.at(i));
        difference = difference | (leftByte ^ rightByte);
    }
    return difference == 0;
}

bool createAccount(const QString &username, const QString &password, UserRole role,
                   User &createdUser, QString &error)
{
    const QString normalizedUsername = username.trimmed();
    static const QRegularExpression validUsername(QString("^[A-Za-z0-9_.-]{3,32}$"));
    if (!validUsername.match(normalizedUsername).hasMatch()) {
        error = QString("Логин должен содержать 3–32 символа: латинские буквы, цифры, точку, дефис или подчёркивание.");
        return false;
    }
    if (password.size() < 8 || password.size() > 256) {
        error = QString("Пароль должен содержать от 8 до 256 символов.");
        return false;
    }

    const QByteArray salt = makeSalt();
    const QByteArray hash = derivePassword(password, salt, pbkdf2Iterations);
    QSqlQuery query(Database::instance().connection());
    if (!query.prepare(QString(
            "INSERT INTO app_user (username, password_salt, password_hash, password_iterations, role) "
            "VALUES (?, ?, ?, ?, ?) RETURNING user_id"))) {
        error = Database::userMessage(query.lastError());
        return false;
    }
    query.addBindValue(normalizedUsername);
    query.addBindValue(salt);
    query.addBindValue(hash);
    query.addBindValue(pbkdf2Iterations);
    query.addBindValue(role == UserRole::Teacher ? QString("teacher")
                                                 : QString("student"));
    if (!query.exec()) {
        const QSqlError cause = query.lastError();
        if (cause.nativeErrorCode() == QString("23505") &&
            role == UserRole::Teacher) {
            QSqlQuery teacherQuery(Database::instance().connection());
            if (teacherQuery.exec(QString(
                    "SELECT EXISTS (SELECT 1 FROM app_user WHERE role = 'teacher')")) &&
                teacherQuery.next() && teacherQuery.value(0).toBool()) {
                error = QString("Аккаунт преподавателя уже зарегистрирован в этой учебной группе.");
            } else {
                error = Database::userMessage(cause);
            }
        } else {
            error = Database::userMessage(cause);
        }
        return false;
    }
    if (!query.next()) {
        error = QString("Не удалось создать аккаунт. Повторите попытку.");
        return false;
    }

    createdUser.id = query.value(0).toLongLong();
    createdUser.username = normalizedUsername;
    createdUser.role = role;
    return true;
}

// Граница C++/Qt → SQL: запросы идут через QSqlQuery(QPSQL), параметры связываются
// через addBindValue, а не подставляются в текст SQL.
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

bool AuthService::accountExists(const QString &condition, bool &result,
                                QString &error) const
{
    // condition формируется только внутри этого файла и не содержит данных пользователя.
    QSqlQuery query(Database::instance().connection());
    const QString sql = QString("SELECT EXISTS (SELECT 1 FROM app_user WHERE %1)").arg(condition);
    if (!query.exec(sql)) {
        error = Database::userMessage(query.lastError());
        return false;
    }
    if (!query.next()) {
        return false;
    }
    result = query.value(0).toBool();
    return true;
}

bool AuthService::hasAccounts(bool &hasAccountsResult, QString &error) const
{
    error.clear();
    if (!accountExists(QString("TRUE"), hasAccountsResult, error)) {
        if (error.isEmpty()) {
            error = QString("Не удалось проверить список учётных записей.");
        }
        return false;
    }
    return true;
}

bool AuthService::hasTeacher(bool &hasTeacherResult, QString &error) const
{
    error.clear();
    if (!accountExists(QString("role = 'teacher'"), hasTeacherResult, error)) {
        if (error.isEmpty()) {
            error = QString("Не удалось проверить учётную запись преподавателя.");
        }
        return false;
    }
    return true;
}

bool AuthService::registerStudent(const QString &username, const QString &password,
                                  User &createdUser, QString &error) const
{
    error.clear();
    return createAccount(username, password, UserRole::Student, createdUser, error);
}

bool AuthService::registerTeacher(const QString &username, const QString &password,
                                  const QString &setupCode, User &createdUser,
                                  QString &error) const
{
    error.clear();
    bool exists = false;
    if (!hasTeacher(exists, error)) {
        return false;
    }
    if (exists) {
        error = QString("В этой учебной группе уже зарегистрирован преподаватель.");
        return false;
    }
    const QByteArray configuredCode = ConnectionSettingsStore::teacherSetupToken().toUtf8();
    const QByteArray suppliedCode = setupCode.toUtf8();
    if (configuredCode.size() < 16 || !constantTimeEqual(configuredCode, suppliedCode)) {
        error = QString(
            "Неверный код настройки. Введите код длиной не менее 16 символов, "
            "полученный у администратора при настройке подключения.");
        return false;
    }
    if (!createAccount(username, password, UserRole::Teacher, createdUser, error)) {
        return false;
    }
    ConnectionSettingsStore::clearTeacherSetupToken();
    return true;
}

optional<User> AuthService::authenticate(const QString &username, const QString &password,
                                              QString &error) const
{
    error.clear();
    const QString normalizedUsername = username.trimmed();
    QSqlQuery query(Database::instance().connection());
    if (!run(query,
             QString("SELECT user_id, username, password_salt, password_hash, "
                            "password_iterations, role FROM app_user WHERE username = ?"),
             {normalizedUsername}, error)) {
        return nullopt;
    }

    if (!query.next()) {
        // Гонка по времени: даже для несуществующего логина тратим столько же времени
        // на PBKDF2, сколько на проверку реального аккаунта.
        const QByteArray dummySalt(saltLength, '\0');
        (void)derivePassword(password, dummySalt, pbkdf2Iterations);
        return nullopt;
    }

    const QByteArray salt = query.value(2).toByteArray();
    const QByteArray storedHash = query.value(3).toByteArray();
    const int iterations = query.value(4).toInt();
    if (salt.size() != saltLength || storedHash.size() != hashLength ||
        iterations < minimumIterations || iterations > maximumIterations) {
        error = QString("Параметры проверки учётной записи повреждены. Обратитесь к администратору.");
        return nullopt;
    }

    const QByteArray candidate = derivePassword(password, salt, iterations);
    if (!constantTimeEqual(candidate, storedHash)) {
        return nullopt;
    }

    const QString role = query.value(5).toString();
    if (role != QString("student") && role != QString("teacher")) {
        error = QString("Для учётной записи назначена неизвестная роль.");
        return nullopt;
    }
    User user;
    user.id = query.value(0).toLongLong();
    user.username = query.value(1).toString();
    user.role = role == QString("teacher") ? UserRole::Teacher : UserRole::Student;
    return user;
}
