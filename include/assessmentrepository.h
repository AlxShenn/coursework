#pragma once

#include "exercise.h"

#include <QDateTime>
#include <QString>
#include <vector>

struct AssessmentVariant {
    std::vector<ExerciseSpec> questions;
};

struct AssessmentDefinition {
    QString title;
    std::vector<AssessmentVariant> variants;
};

struct AssessmentSummary {
    qint64 id = 0;
    QString title;
    QDateTime createdAt;
    bool builtIn = false;
    int variantCount = 0;
    int attempts = 0;
};

struct AssessmentQuestionResult {
    int number = 0;
    QString statement;
    QString submittedAnswer;
    bool correct = false;
};

struct TestSession {
    qint64 testId = 0;
    qint64 assignmentId = 0;
    QString title;
    bool builtIn = false;
    int attemptNumber = 1;
    int variantNumber = 0;
    std::vector<ExerciseSpec> questions;
};

struct AssessmentResult {
    int score = 0;
    int questionCount = 0;
    int attemptNumber = 0;
    int variantNumber = 0;
    QDateTime submittedAt;
    std::vector<AssessmentQuestionResult> questions;
};

struct StudentAssessmentResult {
    QString testTitle;
    QString studentName;
    int score = 0;
    int questionCount = 0;
    int attemptNumber = 0;
    int variantNumber = 0;
    QDateTime submittedAt;
    std::vector<AssessmentQuestionResult> questions;
};

class AssessmentRepository final {
public:
    bool ensureBuiltInTests(QString &error) const;
    std::vector<AssessmentSummary> listForStudent(qint64 studentId, QString &error) const;
    std::vector<AssessmentSummary> listForTeacher(qint64 teacherId, QString &error) const;
    bool createPublished(qint64 teacherId, const AssessmentDefinition &definition,
                         QString &error) const;
    bool start(qint64 studentId, qint64 testId, TestSession &session,
               QString &error) const;
    bool submit(qint64 studentId, const TestSession &session,
                const std::vector<QString> &answers, AssessmentResult &result,
                QString &error) const;
    std::vector<StudentAssessmentResult> resultsForTeacher(qint64 teacherId,
                                                           QString &error) const;
    std::vector<StudentAssessmentResult> resultsForStudent(qint64 studentId,
                                                           QString &error) const;
};
