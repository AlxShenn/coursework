#pragma once

#include <QString>
#include <QWidget>
#include <map>
#include <string>

using namespace std;

class QLabel;
class QFormLayout;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

class ExerciseStrategy;

class PracticePage : public QWidget {
public:
    explicit PracticePage(QWidget *parent = nullptr);

private:
    void selectStrategy(int row);
    void generateRandomProblem();
    void checkAnswer();
    void updateStatement();
    bool readProblem(map<string, string> &values,
                     map<string, string> &data,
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
    map<string, QLineEdit *> mFields;
};
