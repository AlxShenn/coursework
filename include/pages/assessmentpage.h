#pragma once

#include "assessmentrepository.h"
#include "user.h"

#include <QWidget>
#include <vector>

class QLabel;
class QPushButton;
class QTableWidget;

class AssessmentPage final : public QWidget {
public:
    explicit AssessmentPage(User user, QWidget *parent = nullptr);
    void refresh();

private:
    void createTest();
    void showResults();
    void startSelectedTest();
    qint64 selectedTestId() const;

    User mUser;
    AssessmentRepository mRepository;
    std::vector<AssessmentSummary> mTests;
    QTableWidget *mTable = nullptr;
    QLabel *mFeedback = nullptr;
    QPushButton *mStartButton = nullptr;
    QPushButton *mResultsButton = nullptr;
};
