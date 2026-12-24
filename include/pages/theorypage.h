#pragma once

#include "lessonrepository.h"
#include "user.h"

#include <QWidget>
#include <vector>

class QLabel;
class QListWidget;
class QPushButton;
class QTextBrowser;

class TheoryPage final : public QWidget {
public:
    explicit TheoryPage(User user, QWidget *parent = nullptr);
    void refresh();

private:
    void loadTopic(int row);
    void importLesson();
    void exportLesson();

    User mUser;
    LessonRepository mRepository;
    std::vector<LessonRecord> mLessons;
    QListWidget *mTopics = nullptr;
    QTextBrowser *mBrowser = nullptr;
    QLabel *mFeedback = nullptr;
    QPushButton *mImportButton = nullptr;
    QPushButton *mExportButton = nullptr;
};
