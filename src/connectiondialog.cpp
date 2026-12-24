#include "connectiondialog.h"

#include "database.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <string>

using namespace std;

ConnectionDialog::ConnectionDialog(const ConnectionSettings &settings,
                                   const QString &initialError,
                                   QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QString("Подключение к PostgreSQL"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    auto *description = new QLabel(
        QString("Введите параметры, полученные от администратора учебной группы. "
                       "Приложение подключается к PostgreSQL напрямую; используйте только "
                       "доверенную локальную сеть или VPN."), this);
    description->setWordWrap(true);
    layout->addWidget(description);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    mHostEdit = new QLineEdit(settings.host, this);
    mHostEdit->setPlaceholderText(QString("например, 192.168.1.10"));
    mPortEdit = new QSpinBox(this);
    mPortEdit->setRange(1, 65535);
    mPortEdit->setValue(settings.port >= 1 && settings.port <= 65535 ? settings.port : 5432);
    mDatabaseEdit = new QLineEdit(settings.databaseName, this);
    mUserEdit = new QLineEdit(settings.userName, this);
    mPasswordEdit = new QLineEdit(settings.password, this);
    mPasswordEdit->setEchoMode(QLineEdit::Password);
    mPasswordEdit->setPlaceholderText(
        QString("Оставьте пустым, если пароль уже сохранён"));
    mTeacherTokenEdit = new QLineEdit(settings.teacherSetupToken, this);
    mTeacherTokenEdit->setEchoMode(QLineEdit::Password);
    mTeacherTokenEdit->setPlaceholderText(
        QString("Необязательно; только для первого преподавателя"));

    form->addRow(QString("Сервер"), mHostEdit);
    form->addRow(QString("Порт"), mPortEdit);
    form->addRow(QString("База данных"), mDatabaseEdit);
    form->addRow(QString("Пользователь БД"), mUserEdit);
    form->addRow(QString("Пароль БД"), mPasswordEdit);
    form->addRow(QString("Код первого преподавателя"), mTeacherTokenEdit);
    layout->addLayout(form);

    auto *tokenHint = new QLabel(
        QString("Код выдаёт администратор; он нужен только при создании первого аккаунта преподавателя."),
        this);
    tokenHint->setWordWrap(true);
    layout->addWidget(tokenHint);

    mRememberPassword = new QCheckBox(
        QString("Запомнить пароль на этом компьютере"), this);
    mRememberPassword->setChecked(settings.rememberPassword);
    mRememberPassword->setToolTip(
        QString("Пароль сохраняется в незашифрованном файле с доступом только для текущего пользователя ОС."));
    layout->addWidget(mRememberPassword);

    mErrorLabel = new QLabel(this);
    mErrorLabel->setObjectName(QString("errorLabel"));
    mErrorLabel->setWordWrap(true);
    mErrorLabel->setVisible(!initialError.isEmpty());
    mErrorLabel->setText(initialError);
    layout->addWidget(mErrorLabel);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QString("Подключиться"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QString("Отмена"));
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this,
            [this] { connectToDatabase(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    setMinimumWidth(520);
    adjustSize();
    mHostEdit->setFocus();
}

void ConnectionDialog::connectToDatabase()
{
    ConnectionSettings candidate;
    candidate.host = mHostEdit->text().trimmed();
    candidate.port = mPortEdit->value();
    candidate.databaseName = mDatabaseEdit->text().trimmed();
    candidate.userName = mUserEdit->text().trimmed();
    candidate.password = mPasswordEdit->text();
    candidate.teacherSetupToken = mTeacherTokenEdit->text();
    candidate.rememberPassword = mRememberPassword->isChecked();

    if (candidate.host.isEmpty() || candidate.databaseName.isEmpty() || candidate.userName.isEmpty()) {
        showError(QString("Заполните адрес сервера, имя базы данных и пользователя."));
        return;
    }

    QString error;
    Database &database = Database::instance();
    database.close();
    if (!database.open(candidate, error)) {
        database.close();
        showError(error);
        return;
    }
    error = database.checkSchema();
    if (!error.isEmpty()) {
        database.close();
        showError(error);
        return;
    }
    const QString saveError = ConnectionSettingsStore::save(candidate);
    if (!saveError.isEmpty()) {
        database.close();
        showError(saveError);
        return;
    }

    accept();
}

void ConnectionDialog::showError(const QString &message)
{
    mErrorLabel->setText(message);
    mErrorLabel->setVisible(true);
}
