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
    const QString forbidden = QString("\\/:*?\"<>|");
    for (qsizetype index = 0; index < name.size(); ++index) {
        if (forbidden.contains(name.at(index))) {
            name[index] = QLatin1Char('_');
        }
    }
    if (name.isEmpty()) {
        name = QString("lecture");
    }
    if (QFileInfo(name).suffix().compare(QString("md"), Qt::CaseInsensitive) != 0) {
        name += QString(".md");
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
    mFeedback->setObjectName(QString("hint"));
    mFeedback->setWordWrap(true);
    mImportButton = new QPushButton(QString("Импортировать .md…"), this);
    mImportButton->setObjectName(QString("primaryButton"));
    mExportButton = new QPushButton(QString("Экспортировать .md…"), this);
    mExportButton->setObjectName(QString("secondaryButton"));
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
    const auto failRefresh = [this](const QString &message) {
        mFeedback->setObjectName(QString("errorLabel"));
        mFeedback->setText(message);
        mTopics->clear();
        mLessons.clear();
        mBrowser->clear();
        mExportButton->setEnabled(false);
    };
    QString error;
    if (!mRepository.ensureBuiltInLessons(error)) {
        failRefresh(QString("Не удалось подготовить лекции: %1").arg(error));
        return;
    }
    mLessons = mRepository.list(error);
    if (!error.isEmpty()) {
        failRefresh(QString("Не удалось загрузить лекции: %1").arg(error));
        return;
    }
    mFeedback->setObjectName(QString("hint"));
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
    mBrowser->setMarkdown(mLessons.at(static_cast<size_t>(row)).markdown);
}

void TheoryPage::importLesson()
{
    if (mUser.role != UserRole::Teacher) {
        return;
    }
    const QString path = chooseMarkdownFile(
        QString("Импорт лекции"), QString(), false);
    if (path.isEmpty()) {
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QString("Импорт лекции"), file.errorString());
        return;
    }
    const QByteArray bytes = file.read(1024 * 1024 + 1);
    if (file.error() != QFileDevice::NoError) {
        QMessageBox::warning(this, QString("Импорт лекции"), file.errorString());
        return;
    }
    if (bytes.isEmpty() || bytes.size() > 1024 * 1024) {
        QMessageBox::warning(this, QString("Импорт лекции"),
                             QString("Файл должен быть непустым и не превышать 1 МиБ."));
        return;
    }
    const QString markdown = QString::fromUtf8(bytes.constData(), bytes.size());
    if (markdown.toUtf8() != bytes || bytes.contains('\0')) {
        QMessageBox::warning(this, QString("Импорт лекции"),
                             QString("Файл должен содержать корректный текст UTF-8."));
        return;
    }

    const QString title = QFileInfo(path).completeBaseName().trimmed();
    const QString importError = mRepository.addImported(title, markdown, mUser.id);
    if (!importError.isEmpty()) {
        QMessageBox::warning(this, QString("Импорт лекции"), importError);
        return;
    }
    refresh();
    for (int row = mTopics->count() - 1; row >= 0; --row) {
        if (mTopics->item(row)->text() == title) {
            mTopics->setCurrentRow(row);
            break;
        }
    }
    QMessageBox::information(this, QString("Импорт лекции"),
                             QString("Лекция импортирована и доступна учебной группе."));
}

void TheoryPage::exportLesson()
{
    if (mUser.role != UserRole::Teacher) {
        return;
    }
    const int row = mTopics->currentRow();
    if (row < 0 || row >= static_cast<int>(mLessons.size())) {
        QMessageBox::information(this, QString("Экспорт лекции"),
                                 QString("Сначала выберите лекцию."));
        return;
    }

    const LessonRecord &lesson = mLessons.at(static_cast<size_t>(row));
    QString path = chooseMarkdownFile(
        QString("Экспорт лекции"), suggestedMarkdownFileName(lesson.title), true);
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QString(".md");
    }

    QSaveFile file(path);
    const QByteArray bytes = lesson.markdown.toUtf8();
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QString("Экспорт лекции"), file.errorString());
        return;
    }
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        const QString error = file.errorString();
        file.cancelWriting();
        QMessageBox::warning(this, QString("Экспорт лекции"), error);
        return;
    }
    QMessageBox::information(this, QString("Экспорт лекции"),
                             QString("Лекция сохранена в файл:\n%1").arg(path));
}

QString TheoryPage::chooseMarkdownFile(const QString &title, const QString &defaultName,
                                       bool forSaving)
{
    // Диалог открытия требует явного .md, а при сохранении расширение может
    // отсутствовать — тогда его добавит вызывающий код.
    const QString dialogTitle = QString("%1 Markdown").arg(title);
    QString path;
    if (forSaving) {
        path = QFileDialog::getSaveFileName(this, dialogTitle, defaultName,
                                            QString("Markdown (*.md)"));
    } else {
        path = QFileDialog::getOpenFileName(this, dialogTitle, QString(),
                                            QString("Markdown (*.md)"));
    }
    if (path.isEmpty()) {
        return QString();
    }
    const QString suffix = QFileInfo(path).suffix();
    if (!suffix.isEmpty() && suffix.compare(QString("md"), Qt::CaseInsensitive) != 0) {
        QString advice = QString("Выберите файл с расширением .md.");
        if (forSaving) {
            advice = QString("Укажите для файла расширение .md.");
        }
        QMessageBox::warning(this, title, advice);
        return QString();
    }
    return path;
}
