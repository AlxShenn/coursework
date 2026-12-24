#include "authdialog.h"

#include "connectiondialog.h"
#include "connectionsettings.h"
#include "database.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QVBoxLayout>

#include <map>
#include <optional>

using namespace std;

namespace {
const char *const linkButtonStyle =
    "QPushButton { background: transparent; border: none; color: #4d6b5c; "
    "font-size: 12px; text-align: right; }"
    "QPushButton:hover { color: #1d5c40; text-decoration: underline; }";
} // namespace

AuthDialog::AuthDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QString("CryptoMath Educator"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    bool hasAccounts = false;
    if (!mAuthService.hasAccounts(hasAccounts, mSetupError)) {
        mFirstRun = false;
    } else {
        mFirstRun = !hasAccounts;
    }
    QString teacherError;
    if (!mAuthService.hasTeacher(mTeacherExists, teacherError)) {
        if (mSetupError.isEmpty()) {
            mSetupError = teacherError;
        }
    }
    if (mTeacherExists) {
        ConnectionSettingsStore::clearTeacherSetupToken();
    }
    mMode = mFirstRun ? Mode::StudentRegistration : Mode::StudentLogin;

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(10);

    auto *title = new QLabel(QString("CryptoMath Educator"), this);
    title->setObjectName(QString("title"));
    mHint = new QLabel(this);
    mHint->setWordWrap(true);
    mHint->setObjectName(QString("hint"));

    mUsernameEdit = new QLineEdit(this);
    mUsernameEdit->setPlaceholderText(QString("Логин"));
    mUsernameEdit->setMinimumHeight(34);
    mUsernameEdit->setMaxLength(32);
    mUsernameEdit->setValidator(new QRegularExpressionValidator(
        QRegularExpression(QString("[A-Za-z0-9_.-]{0,32}")), mUsernameEdit));

    mPasswordEdit = new QLineEdit(this);
    mPasswordEdit->setEchoMode(QLineEdit::Password);
    mPasswordEdit->setPlaceholderText(QString("Пароль"));
    mPasswordEdit->setMinimumHeight(34);
    mPasswordEdit->setMaxLength(256);

    mConfirmationEdit = new QLineEdit(this);
    mConfirmationEdit->setEchoMode(QLineEdit::Password);
    mConfirmationEdit->setPlaceholderText(QString("Повторите пароль"));
    mConfirmationEdit->setMinimumHeight(34);
    mConfirmationEdit->setMaxLength(256);

    mSetupCodeEdit = new QLineEdit(this);
    mSetupCodeEdit->setEchoMode(QLineEdit::Password);
    mSetupCodeEdit->setPlaceholderText(QString("Одноразовый код настройки преподавателя"));
    mSetupCodeEdit->setMinimumHeight(34);
    mSetupCodeEdit->setMaxLength(256);
    mSetupCodeEdit->setText(ConnectionSettingsStore::teacherSetupToken());

    mErrorLabel = new QLabel(this);
    mErrorLabel->setObjectName(QString("errorLabel"));
    mErrorLabel->setWordWrap(true);
    mErrorLabel->setVisible(false);

    mSubmitButton = new QPushButton(this);
    mSubmitButton->setDefault(true);
    mSubmitButton->setMinimumHeight(36);
    mStudentModeButton = new QPushButton(this);
    mTeacherModeButton = new QPushButton(this);
    mTeacherModeButton->setFlat(true);
    mTeacherModeButton->setStyleSheet(QString(linkButtonStyle));
    mConnectionSettingsButton = new QPushButton(
        QString("Настройки подключения к базе"), this);
    mConnectionSettingsButton->setFlat(true);
    mConnectionSettingsButton->setStyleSheet(mTeacherModeButton->styleSheet());

    layout->addWidget(title);
    layout->addWidget(mHint);
    layout->addWidget(mUsernameEdit);
    layout->addWidget(mPasswordEdit);
    layout->addWidget(mConfirmationEdit);
    layout->addWidget(mSetupCodeEdit);
    layout->addWidget(mErrorLabel);
    layout->addSpacing(4);
    layout->addWidget(mSubmitButton);
    layout->addWidget(mStudentModeButton);
    layout->addWidget(mTeacherModeButton, 0, Qt::AlignRight);
    layout->addWidget(mConnectionSettingsButton, 0, Qt::AlignRight);

    setMinimumWidth(440);
    connect(mSubmitButton, &QPushButton::clicked, this, [this] { submit(); });
    connect(mStudentModeButton, &QPushButton::clicked, this, [this] { toggleStudentMode(); });
    connect(mTeacherModeButton, &QPushButton::clicked, this, [this] { toggleTeacherMode(); });
    connect(mConnectionSettingsButton, &QPushButton::clicked, this,
            [this] { openConnectionSettings(); });
    connect(mUsernameEdit, &QLineEdit::returnPressed, this,
            [this] { mPasswordEdit->setFocus(); });
    connect(mPasswordEdit, &QLineEdit::returnPressed, this, [this] {
        if (mMode == Mode::StudentRegistration || mMode == Mode::TeacherRegistration) {
            mConfirmationEdit->setFocus();
        } else {
            submit();
        }
    });
    connect(mConfirmationEdit, &QLineEdit::returnPressed, this, [this] {
        if (mMode == Mode::TeacherRegistration) {
            mSetupCodeEdit->setFocus();
        } else {
            submit();
        }
    });
    connect(mSetupCodeEdit, &QLineEdit::returnPressed, this, [this] { submit(); });

    updateMode();
    if (!mSetupError.isEmpty()) {
        showError(mSetupError);
        setInputsEnabled(false);
    }
    mUsernameEdit->setFocus();
    adjustSize();
}

User AuthDialog::authenticatedUser() const
{
    return mUser;
}

void AuthDialog::setInputsEnabled(bool enabled)
{
    mSubmitButton->setEnabled(enabled);
    mStudentModeButton->setEnabled(enabled);
    mTeacherModeButton->setEnabled(enabled);
}

void AuthDialog::toggleStudentMode()
{
    if (mMode == Mode::TeacherLogin || mMode == Mode::TeacherRegistration) {
        return;
    }
    mMode = mMode == Mode::StudentRegistration ? Mode::StudentLogin
                                                  : Mode::StudentRegistration;
    showError({});
    updateMode();
}

void AuthDialog::toggleTeacherMode()
{
    if (mMode == Mode::TeacherLogin || mMode == Mode::TeacherRegistration) {
        mMode = mFirstRun ? Mode::StudentRegistration : Mode::StudentLogin;
    } else {
        mMode = mTeacherExists ? Mode::TeacherLogin : Mode::TeacherRegistration;
    }
    showError({});
    updateMode();
}

void AuthDialog::updateMode()
{
    // Тексты для четырёх режимов удобнее задать таблицей, чем вложенными тернарными операторами.
    struct ModeText {
        const char *submit;
        const char *studentToggle;
        const char *hint;
    };
    static const map<Mode, ModeText> texts = {
        {Mode::StudentLogin,
         {"Войти как студент", "Новый аккаунт студента",
          "Введите логин и пароль для входа в профиль студента."}},
        {Mode::StudentRegistration,
         {"Зарегистрироваться как студент", "Уже есть аккаунт? Войти",
          "Создайте профиль студента. Логин: латинские буквы, цифры, «_», «.» и «-». "
          "Пароль хранится в защищённом виде."}},
        {Mode::TeacherLogin,
         {"Войти как преподаватель", "Новый аккаунт студента",
          "Введите логин и пароль преподавателя."}},
        {Mode::TeacherRegistration,
         {"Создать аккаунт преподавателя", "Новый аккаунт студента",
          "Создайте единственный аккаунт преподавателя для учебной группы. "
          "Нужен одноразовый код администратора; если он задан при подключении к базе, "
          "поле уже заполнено."}}
    };
    const bool teacherMode = mMode == Mode::TeacherLogin || mMode == Mode::TeacherRegistration;
    const bool registrationMode = mMode == Mode::StudentRegistration ||
                                  mMode == Mode::TeacherRegistration;
    const bool teacherRegistration = mMode == Mode::TeacherRegistration;
    const ModeText &text = texts.at(mMode);

    mConfirmationEdit->setVisible(registrationMode);
    mSetupCodeEdit->setVisible(teacherRegistration);
    mSubmitButton->setText(QString::fromUtf8(text.submit));
    mStudentModeButton->setVisible(!teacherMode);
    mStudentModeButton->setText(QString::fromUtf8(text.studentToggle));
    QString teacherButtonText;
    if (teacherMode) {
        if (mFirstRun) {
            teacherButtonText = QString("Назад к регистрации студента");
        } else {
            teacherButtonText = QString("Назад ко входу студента");
        }
    } else {
        if (mTeacherExists) {
            teacherButtonText = QString("Войти как преподаватель");
        } else {
            teacherButtonText = QString("Создать аккаунт преподавателя");
        }
    }
    mTeacherModeButton->setText(teacherButtonText);
    mHint->setText(QString::fromUtf8(text.hint));
}

void AuthDialog::openConnectionSettings()
{
    const ConnectionSettings previous = ConnectionSettingsStore::load();
    ConnectionDialog dialog(previous, QString(), this);
    if (dialog.exec() == QDialog::Accepted) {
        refreshDatabaseState();
        return;
    }

    Database &database = Database::instance();
    if (database.isOpen()) {
        return;
    }
    QString error;
    if (!database.open(previous, error)) {
        database.close();
        showError(QString("Не удалось восстановить подключение. %1").arg(error));
        setInputsEnabled(false);
        return;
    }
    error = database.checkSchema();
    if (!error.isEmpty()) {
        database.close();
        showError(QString("Не удалось восстановить подключение. %1").arg(error));
        setInputsEnabled(false);
        return;
    }
    refreshDatabaseState();
}

void AuthDialog::refreshDatabaseState()
{
    QString error;
    bool hasAccounts = false;
    bool hasTeacher = false;
    if (!mAuthService.hasAccounts(hasAccounts, error) ||
        !mAuthService.hasTeacher(hasTeacher, error)) {
        showError(error);
        setInputsEnabled(false);
        return;
    }

    mFirstRun = !hasAccounts;
    mTeacherExists = hasTeacher;
    if (mTeacherExists) {
        ConnectionSettingsStore::clearTeacherSetupToken();
    }
    mSetupCodeEdit->setText(ConnectionSettingsStore::teacherSetupToken());
    mUsernameEdit->clear();
    mPasswordEdit->clear();
    mConfirmationEdit->clear();
    mMode = mFirstRun ? Mode::StudentRegistration : Mode::StudentLogin;
    updateMode();
    setInputsEnabled(true);
    showError({});
}

void AuthDialog::showError(const QString &text)
{
    mErrorLabel->setText(text);
    mErrorLabel->setVisible(!text.isEmpty());
}

void AuthDialog::submit()
{
    showError({});
    const QString username = mUsernameEdit->text().trimmed();
    const QString password = mPasswordEdit->text();
    const bool teacherRegistration = mMode == Mode::TeacherRegistration;
    const bool studentRegistration = mMode == Mode::StudentRegistration;
    const bool registrationMode = teacherRegistration || studentRegistration;

    if (registrationMode && password != mConfirmationEdit->text()) {
        showError(QString("Пароли не совпадают."));
        return;
    }

    if (studentRegistration) {
        QString error;
        if (!mAuthService.registerStudent(username, password, mUser, error)) {
            showError(error);
            return;
        }
    } else if (teacherRegistration) {
        QString error;
        if (!mAuthService.registerTeacher(username, password, mSetupCodeEdit->text(),
                                           mUser, error)) {
            showError(error);
            return;
        }
    } else {
        QString error;
        const optional<User> user = mAuthService.authenticate(username, password, error);
        if (!error.isEmpty()) {
            showError(error);
            return;
        }
        if (!user.has_value()) {
            showError(QString("Неверный логин или пароль."));
            mPasswordEdit->clear();
            mPasswordEdit->setFocus();
            return;
        }
        const bool requestedTeacher = mMode == Mode::TeacherLogin;
        if ((user->role == UserRole::Teacher) != requestedTeacher) {
            showError(requestedTeacher
                ? QString("Эта учётная запись не является аккаунтом преподавателя.")
                : QString("Для этого аккаунта выберите вход как преподаватель."));
            mPasswordEdit->clear();
            mPasswordEdit->setFocus();
            return;
        }
        mUser = *user;
    }

    mPasswordEdit->clear();
    mConfirmationEdit->clear();
    mSetupCodeEdit->clear();
    accept();
}
