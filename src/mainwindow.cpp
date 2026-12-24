#include "mainwindow.h"

#include "pages/assessmentpage.h"
#include "pages/dashboardpage.h"
#include "pages/pageids.h"
#include "pages/practicepage.h"
#include "pages/theorypage.h"

#include <QAction>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QMenu>
#include <QMenuBar>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QWidget>

#include <utility>

using namespace std;

MainWindow::MainWindow(User user, QWidget *parent)
    : QMainWindow(parent), mUser(std::move(user))
{
    const QString role = mUser.role == UserRole::Teacher
        ? QString("преподаватель") : QString("студент");
    setWindowTitle(QString("CryptoMath Educator — %1 (%2)").arg(mUser.username, role));
    setMinimumSize(900, 600);
    resize(1100, 720);
    buildInterface();
    statusBar()->showMessage(
        QString("Профиль: %1 · Роль: %2").arg(mUser.username, role));
    navigateTo(0);
}

void MainWindow::buildInterface()
{
    auto *central = new QWidget(this);
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    mNavigation = new QListWidget(central);
    mNavigation->setObjectName(QString("navigation"));
    mNavigation->setFixedWidth(220);
    mPages = new QStackedWidget(central);

    if (mUser.role == UserRole::Teacher) {
        mNavigation->addItem(QString("Лекции"));
        mNavigation->addItem(QString("Тесты и результаты"));
        mTheoryPage = new TheoryPage(mUser, mPages);
        mAssessmentPage = new AssessmentPage(mUser, mPages);
        mPages->addWidget(mTheoryPage);
        mPages->addWidget(mAssessmentPage);
    } else {
        mNavigation->addItem(QString("Начало"));
        mNavigation->addItem(QString("Лекции"));
        mNavigation->addItem(QString("Практика"));
        mNavigation->addItem(QString("Тестирование"));
        mDashboardPage = new DashboardPage(
            [this](int index) { navigateTo(index); }, mPages);
        mTheoryPage = new TheoryPage(mUser, mPages);
        mPracticePage = new PracticePage(mPages);
        mAssessmentPage = new AssessmentPage(mUser, mPages);
        mPages->addWidget(mDashboardPage);
        mPages->addWidget(mTheoryPage);
        mPages->addWidget(mPracticePage);
        mPages->addWidget(mAssessmentPage);
    }

    root->addWidget(mNavigation);
    root->addWidget(mPages, 1);
    setCentralWidget(central);
    connect(mNavigation, &QListWidget::currentRowChanged,
            this, [this](int row) { navigateTo(row); });

    QMenu *fileMenu = menuBar()->addMenu(QString("Файл"));
    QAction *logoutAction = fileMenu->addAction(QString("Выйти из профиля…"));
    connect(logoutAction, &QAction::triggered, this, [this] {
        if (QMessageBox::question(this, QString("Выход из профиля"),
                QString("Завершить текущий сеанс? Результаты и профиль сохранятся."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            emit logoutRequested();
        }
    });
    fileMenu->addSeparator();
    QAction *quitAction = fileMenu->addAction(QString("Выход"));
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    QMenu *helpMenu = menuBar()->addMenu(QString("Справка"));
    QAction *guideAction = helpMenu->addAction(QString("Руководство"));
    connect(guideAction, &QAction::triggered, this, [this] {
        const QString text = mUser.role == UserRole::Teacher
            ? QString("Просматривайте лекции, импортируйте и экспортируйте их в Markdown, создавайте тесты с ручными или случайными заданиями. Опубликованные тесты доступны студентам учебной группы.")
            : QString("Изучайте лекции, тренируйтесь и проходите тесты. Самостоятельные тесты можно повторять; назначенные тесты сдаются один раз. Подробные результаты доступны в разделе «Мои результаты».");
        QMessageBox::information(this, QString("Руководство"), text);
    });
    QAction *aboutAction = helpMenu->addAction(QString("О программе"));
    connect(aboutAction, &QAction::triggered, this, [this] {
        QMessageBox::about(this, QString("О программе CryptoMath Educator"),
            QString("CryptoMath Educator\n"
                           "Учебная программа по математическим основам криптографии.\n\n"
                           "Профили преподавателя и студента, лекции, практика и тестирование."));
    });
}

void MainWindow::navigateTo(int pageIndex)
{
    if (!mPages || !mNavigation || pageIndex < 0 || pageIndex >= mPages->count()) {
        return;
    }
    if (mNavigation->currentRow() != pageIndex) {
        mNavigation->setCurrentRow(pageIndex);
    }
    mPages->setCurrentIndex(pageIndex);

    if (mUser.role == UserRole::Teacher) {
        if (pageIndex == 0 && mTheoryPage) {
            mTheoryPage->refresh();
        } else if (pageIndex == 1 && mAssessmentPage) {
            mAssessmentPage->refresh();
        }
        return;
    }
    switch (pageIndex) {
    case TheoryPageIndex:
        if (mTheoryPage) mTheoryPage->refresh();
        break;
    case AssessmentPageIndex:
        if (mAssessmentPage) mAssessmentPage->refresh();
        break;
    default:
        break;
    }
}
