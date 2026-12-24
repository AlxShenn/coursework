#pragma once

#include "connectionsettings.h"

#include <QDialog>
#include <string>

using namespace std;

class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class ConnectionDialog : public QDialog {
public:
    explicit ConnectionDialog(const ConnectionSettings &settings,
                              const QString &initialError,
                              QWidget *parent = nullptr);

private:
    void connectToDatabase();
    void showError(const QString &message);

    QLabel *mErrorLabel = nullptr;
    QLineEdit *mHostEdit = nullptr;
    QSpinBox *mPortEdit = nullptr;
    QLineEdit *mDatabaseEdit = nullptr;
    QLineEdit *mUserEdit = nullptr;
    QLineEdit *mPasswordEdit = nullptr;
    QLineEdit *mTeacherTokenEdit = nullptr;
    QCheckBox *mRememberPassword = nullptr;
};
