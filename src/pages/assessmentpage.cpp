#include "pages/assessmentpage.h"

#include "exercise.h"
#include "testbuilderdialog.h"

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QObject>
#include <QPushButton>
#include <QScrollArea>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <cstddef>
#include <utility>

using namespace std;

namespace {
class TestRunDialog final : public QDialog {
public:
    explicit TestRunDialog(const TestSession &session, QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle(QStringLiteral("%1 — вариант %2")
                           .arg(session.title).arg(session.variantNumber));
        setMinimumSize(780, 560);
        auto *root = new QVBoxLayout(this);
        auto *notice = new QLabel(
            QStringLiteral("Вариант %1. Ответьте на все задания. После сдачи будут показаны ваши ответы и результат проверки.")
                .arg(session.variantNumber), this);
        notice->setWordWrap(true);
        notice->setObjectName(QStringLiteral("hint"));
        root->addWidget(notice);

        auto *scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        auto *content = new QWidget(scroll);
        auto *layout = new QVBoxLayout(content);
        int number = 1;
        for (const ExerciseSpec &question : session.questions) {
            const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(question.type);
            auto *label = new QLabel(
                QStringLiteral("%1. %2")
                    .arg(number++)
                    .arg(strategy ? QString::fromUtf8(strategy->statement(question.data).c_str())
                                  : QStringLiteral("Тип задания недоступен")), content);
            label->setWordWrap(true);
            label->setObjectName(QStringLiteral("title"));
            auto *answer = new QLineEdit(content);
            answer->setPlaceholderText(QStringLiteral("Ответ"));
            answer->setMaxLength(100);
            mAnswers.push_back(answer);
            layout->addWidget(label);
            layout->addWidget(answer);
            layout->addSpacing(8);
        }
        layout->addStretch();
        scroll->setWidget(content);
        root->addWidget(scroll, 1);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Сдать тест"));
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        root->addWidget(buttons);
    }

    vector<QString> answers() const
    {
        vector<QString> result;
        result.reserve(mAnswers.size());
        for (const QLineEdit *edit : mAnswers) {
            result.push_back(edit->text().trimmed());
        }
        return result;
    }

private:
    vector<QLineEdit *> mAnswers;
};

QTableWidget *makeResultsTable(QWidget *parent, bool teacher)
{
    auto *table = new QTableWidget(parent);
    table->setColumnCount(6);
    table->setHorizontalHeaderLabels(teacher
        ? QStringList{QStringLiteral("№"), QStringLiteral("Тест"), QStringLiteral("Студент"),
                      QStringLiteral("Баллы"), QStringLiteral("Вариант"), QStringLiteral("Дата сдачи")}
        : QStringList{QStringLiteral("№"), QStringLiteral("Тест"), QStringLiteral("Баллы"),
                      QStringLiteral("Вариант"), QStringLiteral("Попытка"), QStringLiteral("Дата сдачи")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2,
        teacher ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    return table;
}

void showDetailedResult(QWidget *parent, const StudentAssessmentResult &result,
                        bool showStudentName)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("Подробный результат"));
    dialog.resize(920, 600);
    auto *layout = new QVBoxLayout(&dialog);
    auto *summary = new QLabel(&dialog);
    QString summaryText;
    if (showStudentName) {
        summaryText = QStringLiteral("Студент: %1\n").arg(result.studentName);
    }
    summaryText += QStringLiteral(
        "Тест: %1\nБаллы: %2 из %3 · вариант %4 · попытка %5\nДата: %6")
        .arg(result.testTitle)
        .arg(result.score)
        .arg(result.questionCount)
        .arg(result.variantNumber)
        .arg(result.attemptNumber)
        .arg(result.submittedAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm")));
    summary->setText(summaryText);
    summary->setWordWrap(true);
    layout->addWidget(summary);

    auto *table = new QTableWidget(&dialog);
    table->setColumnCount(4);
    table->setHorizontalHeaderLabels({QStringLiteral("№"), QStringLiteral("Задание"),
        showStudentName ? QStringLiteral("Ответ студента") : QStringLiteral("Ваш ответ"),
        QStringLiteral("Проверка")});
    table->setRowCount(static_cast<int>(result.questions.size()));
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setWordWrap(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    for (int row = 0; row < static_cast<int>(result.questions.size()); ++row) {
        const AssessmentQuestionResult &question = result.questions.at(static_cast<std::size_t>(row));
        table->setItem(row, 0, new QTableWidgetItem(QString::number(question.number)));
        table->setItem(row, 1, new QTableWidgetItem(question.statement));
        table->setItem(row, 2, new QTableWidgetItem(
            question.submittedAnswer.isEmpty() ? QStringLiteral("—") : question.submittedAnswer));
        auto *status = new QTableWidgetItem(question.correct
            ? QStringLiteral("Верно") : QStringLiteral("Неверно"));
        status->setForeground(QBrush(QColor(question.correct ? QStringLiteral("#1b5e20")
                                                              : QStringLiteral("#b00020"))));
        status->setTextAlignment(Qt::AlignCenter);
        table->setItem(row, 3, status);
    }
    table->resizeRowsToContents();
    layout->addWidget(table, 1);

    auto *note = new QLabel(
        QStringLiteral("Показаны ответы студента и их проверка. Правильные ответы не раскрываются."),
        &dialog);
    note->setObjectName(QStringLiteral("hint"));
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    dialog.exec();
}
}

AssessmentPage::AssessmentPage(User user, QWidget *parent)
    : QWidget(parent), mUser(::move(user))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(10);
    auto *heading = new QLabel(mUser.role == UserRole::Teacher
                                   ? QStringLiteral("Тесты и результаты студентов")
                                   : QStringLiteral("Тестирование"), this);
    heading->setObjectName(QStringLiteral("title"));
    root->addWidget(heading);

    mTable = new QTableWidget(this);
    mTable->setColumnCount(5);
    mTable->setHorizontalHeaderLabels({QStringLiteral("№ п/п"), QStringLiteral("Название"),
        QStringLiteral("Дата создания"), QStringLiteral("Вариантов"), QStringLiteral("Состояние")});
    mTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mTable->setSelectionMode(QAbstractItemView::SingleSelection);
    mTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mTable->setAlternatingRowColors(true);
    mTable->verticalHeader()->setVisible(false);
    mTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    mTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    mTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    mTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    mTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    root->addWidget(mTable, 1);

    mFeedback = new QLabel(this);
    mFeedback->setObjectName(QStringLiteral("hint"));
    mFeedback->setWordWrap(true);
    root->addWidget(mFeedback);

    auto *actions = new QHBoxLayout;
    mStartButton = new QPushButton(QStringLiteral("Начать / пройти тест"), this);
    mStartButton->setObjectName(QStringLiteral("primaryButton"));
    auto *createButton = new QPushButton(QStringLiteral("＋ Создать тест"), this);
    createButton->setObjectName(QStringLiteral("primaryButton"));
    mResultsButton = new QPushButton(this);
    mResultsButton->setObjectName(QStringLiteral("secondaryButton"));
    const bool teacher = mUser.role == UserRole::Teacher;
    mResultsButton->setText(teacher ? QStringLiteral("Результаты студентов")
                                     : QStringLiteral("Мои результаты"));
    mStartButton->setVisible(!teacher);
    createButton->setVisible(teacher);
    mResultsButton->setVisible(true);
    actions->addWidget(mStartButton);
    actions->addWidget(createButton);
    actions->addWidget(mResultsButton);
    actions->addStretch();
    root->addLayout(actions);

    connect(mTable, &QTableWidget::itemSelectionChanged, this, [this] {
        mStartButton->setEnabled(selectedTestId() > 0);
    });
    connect(mTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        if (mUser.role == UserRole::Student) startSelectedTest();
    });
    connect(mStartButton, &QPushButton::clicked, this, [this] { startSelectedTest(); });
    connect(createButton, &QPushButton::clicked, this, [this] { createTest(); });
    connect(mResultsButton, &QPushButton::clicked, this, [this] { showResults(); });
    mStartButton->setEnabled(false);
    refresh();
}

void AssessmentPage::refresh()
{
    QString error;
    if (!mRepository.ensureBuiltInTests(error)) {
        mFeedback->setObjectName(QStringLiteral("errorLabel"));
        mFeedback->setText(QStringLiteral("Не удалось подготовить тесты: %1").arg(error));
        mTable->setRowCount(0);
        return;
    }
    mTests = mUser.role == UserRole::Teacher
        ? mRepository.listForTeacher(mUser.id, error)
        : mRepository.listForStudent(mUser.id, error);
    if (!error.isEmpty()) {
        mFeedback->setObjectName(QStringLiteral("errorLabel"));
        mFeedback->setText(QStringLiteral("Не удалось загрузить тесты: %1").arg(error));
        mTable->setRowCount(0);
        return;
    }
    mFeedback->setObjectName(QStringLiteral("hint"));
    mFeedback->setText(mUser.role == UserRole::Teacher
        ? QStringLiteral("Новые тесты доступны всей учебной группе. Назначения равномерно распределяются между вариантами.")
        : QStringLiteral("Самостоятельные тесты можно проходить повторно. Назначенный преподавателем тест сдаётся один раз."));
    mTable->setRowCount(static_cast<int>(mTests.size()));
    for (int row = 0; row < static_cast<int>(mTests.size()); ++row) {
        const AssessmentSummary &test = mTests.at(static_cast<std::size_t>(row));
        auto *numberItem = new QTableWidgetItem(QString::number(row + 1));
        numberItem->setData(Qt::UserRole, test.id);
        numberItem->setTextAlignment(Qt::AlignCenter);
        mTable->setItem(row, 0, numberItem);
        mTable->setItem(row, 1, new QTableWidgetItem(test.title));
        mTable->setItem(row, 2, new QTableWidgetItem(
            test.createdAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm"))));
        mTable->setItem(row, 3, new QTableWidgetItem(QString::number(test.variantCount)));
        const QString state = mUser.role == UserRole::Teacher
            ? QStringLiteral("Сдано работ: %1").arg(test.attempts)
            : (test.builtIn
                ? QStringLiteral("Попыток: %1").arg(test.attempts)
                : (test.attempts > 0 ? QStringLiteral("Сдано") : QStringLiteral("Ожидает сдачи")));
        mTable->setItem(row, 4, new QTableWidgetItem(state));
    }
    mStartButton->setEnabled(false);
}

qint64 AssessmentPage::selectedTestId() const
{
    const int row = mTable->currentRow();
    if (row < 0 || !mTable->item(row, 0)) {
        return 0;
    }
    return mTable->item(row, 0)->data(Qt::UserRole).toLongLong();
}

void AssessmentPage::createTest()
{
    if (mUser.role != UserRole::Teacher) {
        return;
    }
    TestBuilderDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString error;
    if (!mRepository.createPublished(mUser.id, dialog.definition(), error)) {
        QMessageBox::warning(this, QStringLiteral("Не удалось создать тест"), error);
        return;
    }
    refresh();
    QMessageBox::information(this, QStringLiteral("Тест опубликован"),
        QStringLiteral("Тест доступен студентам. Новые назначения будут равномерно распределяться между вариантами."));
}

void AssessmentPage::showResults()
{
    const bool teacher = mUser.role == UserRole::Teacher;
    QString error;
    const vector<StudentAssessmentResult> results = teacher
        ? mRepository.resultsForTeacher(mUser.id, error)
        : mRepository.resultsForStudent(mUser.id, error);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, teacher ? QStringLiteral("Результаты студентов")
                                           : QStringLiteral("Мои результаты"), error);
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(teacher ? QStringLiteral("Результаты студентов")
                                  : QStringLiteral("Мои результаты"));
    dialog.resize(1000, 580);
    auto *layout = new QVBoxLayout(&dialog);
    auto *emptyHint = new QLabel(teacher
        ? QStringLiteral("Пока никто не сдал созданные вами тесты.")
        : QStringLiteral("Сданные тесты и подробные результаты появятся здесь."), &dialog);
    emptyHint->setObjectName(QStringLiteral("hint"));
    emptyHint->setVisible(results.empty());
    layout->addWidget(emptyHint);

    auto *table = makeResultsTable(&dialog, teacher);
    table->setRowCount(static_cast<int>(results.size()));
    for (int row = 0; row < static_cast<int>(results.size()); ++row) {
        const StudentAssessmentResult &result = results.at(static_cast<std::size_t>(row));
        table->setItem(row, 0, new QTableWidgetItem(QString::number(row + 1)));
        table->setItem(row, 1, new QTableWidgetItem(result.testTitle));
        if (teacher) {
            table->setItem(row, 2, new QTableWidgetItem(result.studentName));
            table->setItem(row, 3, new QTableWidgetItem(
                QStringLiteral("%1 / %2").arg(result.score).arg(result.questionCount)));
            table->setItem(row, 4, new QTableWidgetItem(QString::number(result.variantNumber)));
        } else {
            table->setItem(row, 2, new QTableWidgetItem(
                QStringLiteral("%1 / %2").arg(result.score).arg(result.questionCount)));
            table->setItem(row, 3, new QTableWidgetItem(QString::number(result.variantNumber)));
            table->setItem(row, 4, new QTableWidgetItem(QString::number(result.attemptNumber)));
        }
        table->setItem(row, 5, new QTableWidgetItem(
            result.submittedAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm"))));
    }
    layout->addWidget(table, 1);

    auto *actionRow = new QHBoxLayout;
    auto *detailsButton = new QPushButton(QStringLiteral("Подробный результат"), &dialog);
    detailsButton->setEnabled(false);
    connect(table, &QTableWidget::itemSelectionChanged, &dialog, [table, detailsButton] {
        detailsButton->setEnabled(table->currentRow() >= 0);
    });
    const auto showRowDetails = [&dialog, table, &results, teacher] {
        const int row = table->currentRow();
        if (row >= 0 && row < static_cast<int>(results.size())) {
            showDetailedResult(&dialog, results.at(static_cast<std::size_t>(row)), teacher);
        }
    };
    connect(detailsButton, &QPushButton::clicked, &dialog, showRowDetails);
    connect(table, &QTableWidget::cellDoubleClicked, &dialog,
            [&showRowDetails](int, int) { showRowDetails(); });
    actionRow->addWidget(detailsButton);
    actionRow->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    actionRow->addWidget(buttons);
    layout->addLayout(actionRow);
    dialog.exec();
}

void AssessmentPage::startSelectedTest()
{
    if (mUser.role != UserRole::Student) {
        return;
    }
    const qint64 testId = selectedTestId();
    if (testId <= 0) {
        QMessageBox::information(this, QStringLiteral("Тестирование"),
                                 QStringLiteral("Сначала выберите тест."));
        return;
    }
    TestSession session;
    QString error;
    if (!mRepository.start(mUser.id, testId, session, error)) {
        QMessageBox::warning(this, QStringLiteral("Тестирование"), error);
        refresh();
        return;
    }
    TestRunDialog dialog(session, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    AssessmentResult result;
    if (!mRepository.submit(mUser.id, session, dialog.answers(), result, error)) {
        QMessageBox::warning(this, QStringLiteral("Не удалось сдать тест"), error);
        return;
    }
    StudentAssessmentResult detailedResult;
    detailedResult.testTitle = session.title;
    detailedResult.studentName = mUser.username;
    detailedResult.score = result.score;
    detailedResult.questionCount = result.questionCount;
    detailedResult.attemptNumber = result.attemptNumber;
    detailedResult.variantNumber = result.variantNumber;
    detailedResult.submittedAt = result.submittedAt;
    detailedResult.questions = result.questions;
    showDetailedResult(this, detailedResult, false);
    refresh();
}
