#include "pages/practicepage.h"

#include "exercise.h"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>

#include <cstddef>

using namespace std;

namespace {
void setFeedbackStyle(QLabel *label, const QString &objectName)
{
    label->setObjectName(objectName);
    label->style()->unpolish(label);
    label->style()->polish(label);
}
}

PracticePage::PracticePage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    mTypes = new QListWidget(this);
    mTypes->setObjectName(QStringLiteral("navigation"));
    mTypes->setMinimumWidth(230);
    const vector<const ExerciseStrategy *> strategies = ExerciseRegistry::instance().strategies();
    for (const ExerciseStrategy *strategy : strategies) {
        mTypes->addItem(QString::fromUtf8(strategy->label().c_str()));
    }
    root->addWidget(mTypes);

    auto *content = new QVBoxLayout;
    content->setSpacing(12);
    mTitle = new QLabel(this);
    mTitle->setObjectName(QStringLiteral("title"));
    mStatement = new QLabel(this);
    mStatement->setWordWrap(true);
    mStatement->setObjectName(QStringLiteral("hint"));
    content->addWidget(mTitle);
    content->addWidget(mStatement);

    mFormHost = new QWidget(this);
    mFormLayout = new QFormLayout(mFormHost);
    mFormLayout->setContentsMargins(0, 0, 0, 0);
    mFormLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    content->addWidget(mFormHost);

    auto *difficultyRow = new QHBoxLayout;
    auto *difficultyLabel = new QLabel(QStringLiteral("Сложность (1–5):"), this);
    mDifficulty = new QSpinBox(this);
    mDifficulty->setRange(1, 5);
    mDifficulty->setValue(3);
    mDifficulty->setToolTip(QStringLiteral(
        "Уровень 1: A и B до 50, показатель степени до 8, четыре коэффициента цепной дроби; "
        "φ(N) для простого N. Уровень 5: A и B до 1 000 000, показатель до 128, "
        "восемь коэффициентов до 13; φ(N) для составного числа с четырьмя простыми множителями."));
    difficultyRow->addWidget(difficultyLabel);
    difficultyRow->addWidget(mDifficulty);
    difficultyRow->addStretch();
    content->addLayout(difficultyRow);

    auto *difficultyHint = new QLabel(
        QStringLiteral("С ростом уровня увеличиваются числа, модуль и показатель степени; "
                       "для функции Эйлера растёт число множителей, для цепной дроби — "
                       "длина и коэффициенты."), this);
    difficultyHint->setWordWrap(true);
    content->addWidget(difficultyHint);

    auto *answerRow = new QHBoxLayout;
    mAnswer = new QLineEdit(this);
    mAnswer->setPlaceholderText(QStringLiteral("Ваш ответ; для дроби — p/q"));
    mAnswer->setMaxLength(100);
    mRandomButton = new QPushButton(QStringLiteral("Случайное условие"), this);
    mRandomButton->setObjectName(QStringLiteral("secondaryButton"));
    mCheckButton = new QPushButton(QStringLiteral("Проверить"), this);
    mCheckButton->setObjectName(QStringLiteral("primaryButton"));
    answerRow->addWidget(mAnswer, 1);
    answerRow->addWidget(mRandomButton);
    answerRow->addWidget(mCheckButton);
    content->addLayout(answerRow);

    mFeedback = new QLabel(this);
    setFeedbackStyle(mFeedback, QStringLiteral("hint"));
    mFeedback->setWordWrap(true);
    content->addWidget(mFeedback);
    content->addStretch();
    root->addLayout(content, 1);

    connect(mTypes, &QListWidget::currentRowChanged,
            this, [this](int row) { selectStrategy(row); });
    connect(mRandomButton, &QPushButton::clicked, this,
            [this] { generateRandomProblem(); });
    connect(mCheckButton, &QPushButton::clicked, this,
            [this] { checkAnswer(); });
    connect(mAnswer, &QLineEdit::returnPressed, this,
            [this] { checkAnswer(); });
    connect(mDifficulty, qOverload<int>(&QSpinBox::valueChanged), this,
            [this](int) { generateRandomProblem(); });

    if (!strategies.empty()) {
        mTypes->setCurrentRow(0);
        generateRandomProblem();
    }
}

void PracticePage::selectStrategy(int row)
{
    const vector<const ExerciseStrategy *> strategies = ExerciseRegistry::instance().strategies();
    if (row < 0 || row >= static_cast<int>(strategies.size())) {
        mStrategy = nullptr;
        return;
    }
    mStrategy = strategies.at(static_cast<std::size_t>(row));
    mTitle->setText(QString::fromUtf8(mStrategy->label().c_str()));
    setFeedbackStyle(mFeedback, QStringLiteral("hint"));
    mFeedback->clear();
    mAnswer->clear();
    while (QLayoutItem *item = mFormLayout->takeAt(0)) {
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }
    mFields.clear();
    for (const ExerciseField &field : mStrategy->fields()) {
        auto *edit = new QLineEdit(QString::fromUtf8(field.defaultValue.c_str()), mFormHost);
        edit->setPlaceholderText(QString::fromUtf8(field.placeholder.c_str()));
        edit->setMaxLength(200);
        mFields.emplace(field.key, edit);
        mFormLayout->addRow(QString::fromUtf8(field.label.c_str()), edit);
        connect(edit, &QLineEdit::textChanged, this, [this] {
            setFeedbackStyle(mFeedback, QStringLiteral("hint"));
            mFeedback->clear();
            updateStatement();
        });
    }
    updateStatement();
}

void PracticePage::generateRandomProblem()
{
    if (!mStrategy) {
        return;
    }
    const quint32 seed = QRandomGenerator::global()->generate();
    const ExerciseData data = mStrategy->generate(mDifficulty->value(), seed);
    for (const auto &entry : mFields) {
        const auto value = data.find(entry.first);
        if (value != data.end()) {
            entry.second->setText(QString::fromUtf8(value->second.c_str()));
        }
    }
    mAnswer->clear();
    setFeedbackStyle(mFeedback, QStringLiteral("hint"));
    mFeedback->clear();
    updateStatement();
}

bool PracticePage::readProblem(map<string, string> &values, ExerciseData &data,
                               QString &error) const
{
    values.clear();
    if (!mStrategy) {
        error = QStringLiteral("Сначала выберите тип задания.");
        return false;
    }
    for (const auto &entry : mFields) {
        values[entry.first] = entry.second->text().trimmed().toStdString();
    }
    string validationError;
    if (!mStrategy->buildData(values, data, validationError)) {
        error = QString::fromUtf8(validationError.c_str());
        return false;
    }
    error.clear();
    return true;
}

void PracticePage::updateStatement()
{
    if (!mStrategy) {
        mStatement->clear();
        return;
    }
    map<string, string> values;
    ExerciseData data;
    QString error;
    if (!readProblem(values, data, error)) {
        mStatement->setText(error);
        return;
    }
    mStatement->setText(QString::fromUtf8(mStrategy->statement(data).c_str()));
}

void PracticePage::checkAnswer()
{
    map<string, string> values;
    ExerciseData data;
    QString error;
    if (!readProblem(values, data, error)) {
        setFeedbackStyle(mFeedback, QStringLiteral("warningLabel"));
        mFeedback->setText(error);
        return;
    }
    const ExerciseCheck result = mStrategy->check(data, mAnswer->text().trimmed().toStdString());
    setFeedbackStyle(mFeedback, result.valid && result.correct
                                  ? QStringLiteral("successLabel")
                                  : QStringLiteral("warningLabel"));
    mFeedback->setText(QString::fromUtf8(result.message.c_str()));
}
