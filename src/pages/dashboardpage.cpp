#include "pages/dashboardpage.h"

#include "pages/pageids.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

using namespace std;

DashboardPage::DashboardPage(NavigateCallback navigate, QWidget *parent)
    : QWidget(parent), mNavigate(std::move(navigate))
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(32, 28, 32, 28);
    layout->setSpacing(16);

    auto *title = new QLabel(QString("CryptoMath Educator"), this);
    title->setObjectName(QString("title"));

    auto *lead = new QLabel(
        QString("Учебная программа по математическим основам криптографии.\n\n"
                       "В разделе «Лекции» разобраны пять тем: алгебраические структуры, "
                       "сравнения по модулю, простые числа и функция Эйлера, алгоритм "
                       "Евклида и реализация на C++. В разделе «Практика» можно решать "
                       "случайные и введённые вручную задания с проверкой результата."), this);
    lead->setWordWrap(true);

    auto *buttons = new QHBoxLayout;
    auto *practice = new QPushButton(QString("Начать практику"), this);
    auto *theory = new QPushButton(QString("Открыть лекции"), this);
    auto *testing = new QPushButton(QString("Перейти к тестам"), this);
    buttons->addWidget(practice);
    buttons->addWidget(theory);
    buttons->addWidget(testing);
    buttons->addStretch();

    auto *note = new QLabel(
        QString("Лекции, тесты и результаты доступны всей учебной группе."),
        this);
    note->setWordWrap(true);
    note->setObjectName(QString("hint"));

    layout->addWidget(title);
    layout->addWidget(lead);
    layout->addLayout(buttons);
    layout->addWidget(note);
    layout->addStretch();

    connect(practice, &QPushButton::clicked, this, [this] {
        if (mNavigate) mNavigate(PracticePageIndex);
    });
    connect(theory, &QPushButton::clicked, this, [this] {
        if (mNavigate) mNavigate(TheoryPageIndex);
    });
    connect(testing, &QPushButton::clicked, this, [this] {
        if (mNavigate) mNavigate(AssessmentPageIndex);
    });
}
