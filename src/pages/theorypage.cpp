#include "pages/theorypage.h"

#include <QByteArray>
#include <QFile>
#include <QFileDialog>
#include <QFileDevice>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <cstddef>

using namespace std;

namespace {
QString suggestedMarkdownFileName(const QString &title)
{
    QString name = title.trimmed();
    const QString forbidden = QStringLiteral("\\/:*?\"<>|");
    for (qsizetype index = 0; index < name.size(); ++index) {
        if (forbidden.contains(name.at(index))) {
            name[index] = QLatin1Char('_');
        }
    }
    if (name.isEmpty()) {
        name = QStringLiteral("lecture");
    }
    if (QFileInfo(name).suffix().compare(QStringLiteral("md"), Qt::CaseInsensitive) != 0) {
        name += QStringLiteral(".md");
    }
    return name;
}
}

TheoryPage::TheoryPage(User user, QWidget *parent)
    : QWidget(parent), mUser(user)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(8);

    auto *toolbar = new QHBoxLayout;
    mFeedback = new QLabel(this);
    mFeedback->setObjectName(QStringLiteral("hint"));
    mFeedback->setWordWrap(true);
    mImportButton = new QPushButton(QStringLiteral("Импортировать .md…"), this);
    mImportButton->setObjectName(QStringLiteral("primaryButton"));
    mExportButton = new QPushButton(QStringLiteral("Экспортировать .md…"), this);
    mExportButton->setObjectName(QStringLiteral("secondaryButton"));
    const bool isTeacher = mUser.role == UserRole::Teacher;
    mImportButton->setVisible(isTeacher);
    mExportButton->setVisible(isTeacher);
    mExportButton->setEnabled(false);
    toolbar->addWidget(mFeedback, 1);
    toolbar->addWidget(mImportButton);
    toolbar->addWidget(mExportButton);
    root->addLayout(toolbar);

    auto *splitter = new QSplitter(this);
    mTopics = new QListWidget(splitter);
    mTopics->setMinimumWidth(235);
    mBrowser = new QTextBrowser(splitter);
    mBrowser->setOpenExternalLinks(false);
    splitter->addWidget(mTopics);
    splitter->addWidget(mBrowser);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    root->addWidget(splitter, 1);

    connect(mTopics, &QListWidget::currentRowChanged,
            this, [this](int row) {
                loadTopic(row);
                mExportButton->setEnabled(mUser.role == UserRole::Teacher && row >= 0);
            });
    connect(mImportButton, &QPushButton::clicked,
            this, [this] { importLesson(); });
    connect(mExportButton, &QPushButton::clicked,
            this, [this] { exportLesson(); });
    refresh();
}

void TheoryPage::refresh()
{
    QString error;
    if (!mRepository.ensureBuiltInLessons(error)) {
        mFeedback->setObjectName(QStringLiteral("errorLabel"));
        mFeedback->setText(QStringLiteral("Не удалось подготовить лекции: %1").arg(error));
        mTopics->clear();
        mLessons.clear();
        mBrowser->clear();
        mExportButton->setEnabled(false);
        return;
    }
    mLessons = mRepository.list(error);
    if (!error.isEmpty()) {
        mFeedback->setObjectName(QStringLiteral("errorLabel"));
        mFeedback->setText(QStringLiteral("Не удалось загрузить лекции: %1").arg(error));
        mTopics->clear();
        mLessons.clear();
        mBrowser->clear();
        mExportButton->setEnabled(false);
        return;
    }
    mFeedback->setObjectName(QStringLiteral("hint"));
    mFeedback->clear();
    mTopics->clear();
    for (const LessonRecord &lesson : mLessons) {
        mTopics->addItem(lesson.title);
    }
    if (!mLessons.empty()) {
        mTopics->setCurrentRow(0);
    } else {
        mBrowser->clear();
        mExportButton->setEnabled(false);
    }
}

void TheoryPage::loadTopic(int row)
{
    if (row < 0 || row >= static_cast<int>(mLessons.size())) {
        mBrowser->clear();
        return;
    }
    mBrowser->setMarkdown(mLessons.at(static_cast<std::size_t>(row)).markdown);
}

void TheoryPage::importLesson()
{
    if (mUser.role != UserRole::Teacher) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Импорт лекции Markdown"), QString(),
        QStringLiteral("Markdown (*.md)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().compare(QStringLiteral("md"), Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(this, QStringLiteral("Импорт лекции"),
                             QStringLiteral("Выберите файл с расширением .md."));
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("Импорт лекции"), file.errorString());
        return;
    }
    const QByteArray bytes = file.read(1024 * 1024 + 1);
    if (file.error() != QFileDevice::NoError) {
        QMessageBox::warning(this, QStringLiteral("Импорт лекции"), file.errorString());
        return;
    }
    if (bytes.isEmpty() || bytes.size() > 1024 * 1024) {
        QMessageBox::warning(this, QStringLiteral("Импорт лекции"),
                             QStringLiteral("Файл должен быть непустым и не превышать 1 МиБ."));
        return;
    }
    const QString markdown = QString::fromUtf8(bytes.constData(), bytes.size());
    if (markdown.toUtf8() != bytes || bytes.contains('\0')) {
        QMessageBox::warning(this, QStringLiteral("Импорт лекции"),
                             QStringLiteral("Файл должен содержать корректный текст UTF-8."));
        return;
    }

    const QString title = QFileInfo(path).completeBaseName().trimmed();
    QString error;
    if (!mRepository.addImported(title, markdown, mUser.id, error)) {
        QMessageBox::warning(this, QStringLiteral("Импорт лекции"), error);
        return;
    }
    refresh();
    for (int row = mTopics->count() - 1; row >= 0; --row) {
        if (mTopics->item(row)->text() == title) {
            mTopics->setCurrentRow(row);
            break;
        }
    }
    QMessageBox::information(this, QStringLiteral("Импорт лекции"),
                             QStringLiteral("Лекция импортирована и доступна учебной группе."));
}

void TheoryPage::exportLesson()
{
    if (mUser.role != UserRole::Teacher) {
        return;
    }
    const int row = mTopics->currentRow();
    if (row < 0 || row >= static_cast<int>(mLessons.size())) {
        QMessageBox::information(this, QStringLiteral("Экспорт лекции"),
                                 QStringLiteral("Сначала выберите лекцию."));
        return;
    }

    const LessonRecord &lesson = mLessons.at(static_cast<std::size_t>(row));
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Экспорт лекции Markdown"),
        suggestedMarkdownFileName(lesson.title), QStringLiteral("Markdown (*.md)"));
    if (path.isEmpty()) {
        return;
    }
    const QString suffix = QFileInfo(path).suffix();
    if (suffix.isEmpty()) {
        path += QStringLiteral(".md");
    } else if (suffix.compare(QStringLiteral("md"), Qt::CaseInsensitive) != 0) {
        QMessageBox::warning(this, QStringLiteral("Экспорт лекции"),
                             QStringLiteral("Укажите для файла расширение .md."));
        return;
    }

    QSaveFile file(path);
    const QByteArray bytes = lesson.markdown.toUtf8();
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("Экспорт лекции"), file.errorString());
        return;
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        const QString error = file.errorString();
        file.cancelWriting();
        QMessageBox::warning(this, QStringLiteral("Экспорт лекции"), error);
        return;
    }
    QMessageBox::information(this, QStringLiteral("Экспорт лекции"),
                             QStringLiteral("Лекция сохранена в файл:\n%1").arg(path));
}
