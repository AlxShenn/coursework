#pragma once

#include "authservice.h"

#include <QDialog>
#include <string>

using namespace std;

class QLabel;
class QLineEdit;
class QPushButton;

class AuthDialog : public QDialog {
public:
    explicit AuthDialog(QWidget *parent = nullptr);

    User authenticatedUser() const;

private:
    enum class Mode {
        StudentLogin,
        StudentRegistration,
        TeacherLogin,
        TeacherRegistration
    };

    void submit();
    void toggleStudentMode();
    void toggleTeacherMode();
    void updateMode();
    void openConnectionSettings();
    void refreshDatabaseState();
    void showError(const QString &text);
    void setInputsEnabled(bool enabled);

    AuthService mAuthService;
    User mUser;
    Mode mMode = Mode::StudentLogin;
    bool mFirstRun = false;
    bool mTeacherExists = false;
    QString mSetupError;

    QLabel *mHint = nullptr;
    QLabel *mErrorLabel = nullptr;
    QLineEdit *mUsernameEdit = nullptr;
    QLineEdit *mPasswordEdit = nullptr;
    QLineEdit *mConfirmationEdit = nullptr;
    QLineEdit *mSetupCodeEdit = nullptr;
    QPushButton *mSubmitButton = nullptr;
    QPushButton *mStudentModeButton = nullptr;
    QPushButton *mTeacherModeButton = nullptr;
    QPushButton *mConnectionSettingsButton = nullptr;
};
