#pragma once

#include <QString>
#include <QWidget>
#include <map>
#include <string>

class QLabel;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

class ExerciseStrategy;

class PracticePage final : public QWidget {
public:
    explicit PracticePage(QWidget *parent = nullptr);

private:
    void selectStrategy(int row);
    void generateRandomProblem();
    void checkAnswer();
    void updateStatement();
    bool readProblem(std::map<std::string, std::string> &values,
                     std::map<std::string, std::string> &data,
                     QString &error) const;

    const ExerciseStrategy *mStrategy = nullptr;
    QListWidget *mTypes = nullptr;
    QWidget *mFormHost = nullptr;
    QFormLayout *mFormLayout = nullptr;
    QLabel *mTitle = nullptr;
    QLabel *mStatement = nullptr;
    QLabel *mFeedback = nullptr;
    QLineEdit *mAnswer = nullptr;
    QPushButton *mRandomButton = nullptr;
    QPushButton *mCheckButton = nullptr;
    QSpinBox *mDifficulty = nullptr;
    std::map<std::string, QLineEdit *> mFields;
};
