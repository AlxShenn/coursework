#include "testbuilderdialog.h"

#include "exercise.h"

#include <QAbstractItemView>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRandomGenerator>
#include <QStringList>
#include <QSpinBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <set>
#include <utility>

using namespace std;

namespace {
class ManualExerciseDialog final : public QDialog {
public:
    explicit ManualExerciseDialog(const ExerciseStrategy *strategy, QWidget *parent = nullptr)
        : QDialog(parent), mStrategy(strategy)
    {
        setWindowTitle(QStringLiteral("Ввести условие вручную"));
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        for (const ExerciseField &field : mStrategy->fields()) {
            auto *edit = new QLineEdit(QString::fromUtf8(field.defaultValue.c_str()), this);
            edit->setPlaceholderText(QString::fromUtf8(field.placeholder.c_str()));
            edit->setMaxLength(200);
            mFields.emplace(field.key, edit);
            form->addRow(QString::fromUtf8(field.label.c_str()), edit);
        }
        auto *hint = new QLabel(
            QStringLiteral("Это условие будет одинаковым во всех вариантах теста."), this);
        hint->setWordWrap(true);
        hint->setObjectName(QStringLiteral("hint"));
        layout->addWidget(hint);
        layout->addLayout(form);
        mError = new QLabel(this);
        mError->setObjectName(QStringLiteral("warningLabel"));
        mError->setWordWrap(true);
        layout->addWidget(mError);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            map<string, string> values;
            for (const auto &entry : mFields) {
                values[entry.first] = entry.second->text().trimmed().toStdString();
            }
            string error;
            if (!mStrategy->buildData(values, mData, error)) {
                mError->setText(QString::fromUtf8(error.c_str()));
                return;
            }
            accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
    }

    ExerciseData data() const
    {
        return mData;
    }

private:
    const ExerciseStrategy *mStrategy = nullptr;
    map<string, QLineEdit *> mFields;
    ExerciseData mData;
    QLabel *mError = nullptr;
};

const ExerciseStrategy *strategyAt(int index)
{
    const vector<const ExerciseStrategy *> strategies = ExerciseRegistry::instance().strategies();
    if (index < 0 || index >= static_cast<int>(strategies.size())) {
        return nullptr;
    }
    return strategies.at(static_cast<std::size_t>(index));
}
}

TestBuilderDialog::TestBuilderDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Создание теста для студентов"));
    setMinimumSize(820, 540);
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    mTitleEdit = new QLineEdit(this);
    mTitleEdit->setMaxLength(200);
    mTitleEdit->setPlaceholderText(QStringLiteral("Например: Контрольная работа №1"));
    mVariantCount = new QSpinBox(this);
    mVariantCount->setRange(1, 20);
    mVariantCount->setValue(3);
    mDifficulty = new QSpinBox(this);
    mDifficulty->setRange(1, 5);
    mDifficulty->setValue(3);
    mDifficulty->setToolTip(QStringLiteral(
        "Уровень 1: A и B до 50, показатель степени до 8, четыре коэффициента цепной дроби; "
        "φ(N) для простого N. Уровень 5: A и B до 1 000 000, показатель до 128, "
        "восемь коэффициентов до 13; φ(N) для составного числа с четырьмя простыми множителями."));
    form->addRow(QStringLiteral("Название теста:"), mTitleEdit);
    form->addRow(QStringLiteral("Число вариантов:"), mVariantCount);
    form->addRow(QStringLiteral("Сложность случайных заданий (1–5):"), mDifficulty);
    layout->addLayout(form);
    auto *difficultyHint = new QLabel(
        QStringLiteral("Сложность растёт за счёт диапазонов операндов и модулей, "
                       "показателя степени, числа простых множителей для φ(n), "
                       "а также длины и коэффициентов цепной дроби. Это уровень "
                       "генератора заданий, а не оценка знаний."), this);
    difficultyHint->setWordWrap(true);
    difficultyHint->setObjectName(QStringLiteral("hint"));
    layout->addWidget(difficultyHint);
    auto *variantHint = new QLabel(
        QStringLiteral("Случайные задания генерируются отдельно для каждого варианта. "
                       "Введённые вручную задания повторяются во всех вариантах; "
                       "распределение назначений между вариантами сбалансировано."), this);
    variantHint->setWordWrap(true);
    variantHint->setObjectName(QStringLiteral("hint"));
    layout->addWidget(variantHint);

    mQuestionsTable = new QTableWidget(this);
    mQuestionsTable->setColumnCount(4);
    mQuestionsTable->setHorizontalHeaderLabels({QStringLiteral("№"), QStringLiteral("Тип"),
        QStringLiteral("Условие"), QStringLiteral("Источник")});
    mQuestionsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mQuestionsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    mQuestionsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mQuestionsTable->verticalHeader()->setVisible(false);
    mQuestionsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    mQuestionsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    mQuestionsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    mQuestionsTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    layout->addWidget(mQuestionsTable, 1);

    auto *actions = new QHBoxLayout;
    auto *manualButton = new QPushButton(QStringLiteral("＋ Ввести задание"), this);
    manualButton->setObjectName(QStringLiteral("secondaryButton"));
    auto *randomButton = new QPushButton(QStringLiteral("＋ Случайное задание"), this);
    randomButton->setObjectName(QStringLiteral("primaryButton"));
    auto *removeButton = new QPushButton(QStringLiteral("Удалить выбранное"), this);
    removeButton->setObjectName(QStringLiteral("dangerButton"));
    actions->addWidget(manualButton);
    actions->addWidget(randomButton);
    actions->addWidget(removeButton);
    actions->addStretch();
    layout->addLayout(actions);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Опубликовать тест"));
    connect(manualButton, &QPushButton::clicked, this, [this] { addManualQuestion(); });
    connect(randomButton, &QPushButton::clicked, this, [this] { addRandomQuestion(); });
    connect(removeButton, &QPushButton::clicked, this, [this] { removeSelectedQuestion(); });
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (finalizeDefinition()) {
            accept();
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

AssessmentDefinition TestBuilderDialog::definition() const
{
    return mDefinition;
}

void TestBuilderDialog::addRandomQuestion()
{
    chooseType(true);
}

void TestBuilderDialog::addManualQuestion()
{
    chooseType(false);
}

void TestBuilderDialog::chooseType(bool random)
{
    const vector<const ExerciseStrategy *> strategies = ExerciseRegistry::instance().strategies();
    QStringList labels;
    for (const ExerciseStrategy *strategy : strategies) {
        labels << QString::fromUtf8(strategy->label().c_str());
    }
    bool accepted = false;
    const QString selected = QInputDialog::getItem(
        this, QStringLiteral("Тип задания"), QStringLiteral("Выберите тип:"),
        labels, 0, false, &accepted);
    if (!accepted) {
        return;
    }
    const int index = labels.indexOf(selected);
    const ExerciseStrategy *strategy = strategyAt(index);
    if (!strategy) {
        return;
    }
    ExerciseSpec question;
    question.type = strategy->id();
    bool randomQuestion = random;
    if (randomQuestion) {
        question.data = strategy->generate(mDifficulty->value(),
                                           QRandomGenerator::global()->generate());
    } else {
        ManualExerciseDialog dialog(strategy, this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        question.data = dialog.data();
    }
    mQuestions.push_back({::move(question), randomQuestion});
    refreshTable();
}

void TestBuilderDialog::removeSelectedQuestion()
{
    const int row = mQuestionsTable->currentRow();
    if (row < 0 || row >= static_cast<int>(mQuestions.size())) {
        return;
    }
    mQuestions.erase(mQuestions.begin() + row);
    refreshTable();
}

void TestBuilderDialog::refreshTable()
{
    mQuestionsTable->setRowCount(static_cast<int>(mQuestions.size()));
    for (int row = 0; row < static_cast<int>(mQuestions.size()); ++row) {
        const BuilderQuestion &item = mQuestions.at(static_cast<std::size_t>(row));
        const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(item.question.type);
        mQuestionsTable->setItem(row, 0, new QTableWidgetItem(QString::number(row + 1)));
        mQuestionsTable->setItem(row, 1, new QTableWidgetItem(
            strategy ? QString::fromUtf8(strategy->label().c_str()) : QStringLiteral("Неизвестно")));
        mQuestionsTable->setItem(row, 2, new QTableWidgetItem(
            item.random ? QStringLiteral("Условие будет создано отдельно для каждого варианта")
                        : (strategy ? QString::fromUtf8(
                               strategy->statement(item.question.data).c_str()) : QString())));
        mQuestionsTable->setItem(row, 3, new QTableWidgetItem(
            item.random ? QStringLiteral("Случайное") : QStringLiteral("Вручную")));
    }
}

bool TestBuilderDialog::finalizeDefinition()
{
    const QString title = mTitleEdit->text().trimmed();
    if (title.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Название теста"),
                             QStringLiteral("Введите название теста."));
        mTitleEdit->setFocus();
        return false;
    }
    if (mQuestions.empty()) {
        QMessageBox::warning(this, QStringLiteral("Состав теста"),
                             QStringLiteral("Добавьте хотя бы одно задание."));
        return false;
    }
    if (mVariantCount->value() > 1 &&
        none_of(mQuestions.begin(), mQuestions.end(),
                [](const BuilderQuestion &question) { return question.random; })) {
        QMessageBox::warning(this, QStringLiteral("Варианты теста"),
            QStringLiteral("Чтобы варианты отличались, добавьте хотя бы одно случайное задание. "
                           "Введённые вручную задания повторяются во всех вариантах."));
        return false;
    }

    mDefinition.title = title;
    mDefinition.variants.clear();
    const std::uint32_t baseSeed = QRandomGenerator::global()->generate();
    vector<set<ExerciseData>> generatedByVariant(mQuestions.size());
    for (int variantIndex = 0; variantIndex < mVariantCount->value(); ++variantIndex) {
        AssessmentVariant variant;
        for (std::size_t questionIndex = 0; questionIndex < mQuestions.size(); ++questionIndex) {
            const BuilderQuestion &source = mQuestions[questionIndex];
            ExerciseSpec generated = source.question;
            if (source.random) {
                const ExerciseStrategy *strategy = ExerciseRegistry::instance().find(source.question.type);
                if (!strategy) {
                    QMessageBox::warning(this, QStringLiteral("Состав теста"),
                                         QStringLiteral("Для одного из заданий нет обработчика."));
                    return false;
                }
                bool foundUniqueCondition = false;
                for (std::uint32_t attempt = 0; attempt < 512; ++attempt) {
                    const std::uint32_t seed = baseSeed +
                        static_cast<std::uint32_t>(variantIndex + 1) * 7919u +
                        static_cast<std::uint32_t>(questionIndex) * 131u + attempt * 104729u;
                    ExerciseData candidate = strategy->generate(mDifficulty->value(), seed);
                    if (generatedByVariant[questionIndex].insert(candidate).second) {
                        generated.data = ::move(candidate);
                        foundUniqueCondition = true;
                        break;
                    }
                }
                if (!foundUniqueCondition) {
                    QMessageBox::warning(this, QStringLiteral("Варианты теста"),
                        QStringLiteral("Не удалось создать разные условия для всех вариантов. "
                                       "Уменьшите число вариантов или выберите более высокую сложность."));
                    return false;
                }
            }
            variant.questions.push_back(::move(generated));
        }
        mt19937 generator(baseSeed + static_cast<std::uint32_t>(variantIndex) * 104729u);
        shuffle(variant.questions.begin(), variant.questions.end(), generator);
        mDefinition.variants.push_back(::move(variant));
    }
    return true;
}
