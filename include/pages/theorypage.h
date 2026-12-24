#pragma once

#include "lessonrepository.h"
#include "user.h"

#include <QWidget>
#include <vector>

using namespace std;

class QLabel;
class QListWidget;
class QPushButton;
class QTextBrowser;

class TheoryPage : public QWidget {
public:
    explicit TheoryPage(User user, QWidget *parent = nullptr);
    void refresh();

private:
    void loadTopic(int row);
    void importLesson();
    void exportLesson();
    // Общий для импорта/экспорта диалог выбора .md-файла; пустая строка = отказ.
    QString chooseMarkdownFile(const QString &title, const QString &defaultName,
                               bool forSaving);

    User mUser;
    LessonRepository mRepository;
    vector<LessonRecord> mLessons;
    QListWidget *mTopics = nullptr;
    QTextBrowser *mBrowser = nullptr;
    QLabel *mFeedback = nullptr;
    QPushButton *mImportButton = nullptr;
    QPushButton *mExportButton = nullptr;
};
