#pragma once

#include "assessmentrepository.h"

#include <QDialog>
#include <vector>

class QCheckBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

class TestBuilderDialog final : public QDialog {
public:
    explicit TestBuilderDialog(QWidget *parent = nullptr);

    AssessmentDefinition definition() const;

private:
    struct BuilderQuestion {
        ExerciseSpec question;
        bool random = false;
    };

    void addRandomQuestion();
    void addManualQuestion();
    void removeSelectedQuestion();
    void chooseType(bool random);
    void refreshTable();
    bool finalizeDefinition();

    AssessmentDefinition mDefinition;
    std::vector<BuilderQuestion> mQuestions;
    QLineEdit *mTitleEdit = nullptr;
    QSpinBox *mVariantCount = nullptr;
    QSpinBox *mDifficulty = nullptr;
    QTableWidget *mQuestionsTable = nullptr;
};
