#pragma once

#include "user.h"

#include <QMainWindow>
#include <string>

using namespace std;

class AssessmentPage;
class DashboardPage;
class QListWidget;
class PracticePage;
class QStackedWidget;
class TheoryPage;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(User user, QWidget *parent = nullptr);

signals:
    void logoutRequested();

private:
    void buildInterface();
    void navigateTo(int pageIndex);

    User mUser;
    QListWidget *mNavigation = nullptr;
    QStackedWidget *mPages = nullptr;
    DashboardPage *mDashboardPage = nullptr;
    TheoryPage *mTheoryPage = nullptr;
    PracticePage *mPracticePage = nullptr;
    AssessmentPage *mAssessmentPage = nullptr;
};
