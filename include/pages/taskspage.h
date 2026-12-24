#pragma once

#include "taskrepository.h"

#include <QWidget>

#include <functional>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class TasksPage final : public QWidget {
public:
    using DataChangedCallback = std::function<void()>;

    TasksPage(qint64 userId, DataChangedCallback dataChanged,
              QWidget *parent = nullptr);
    void refresh();

private:
    void applyFilters();
    void createTask();
    void editTask();
    void deleteTask();
    void exportByAlgorithm();
    void viewSecondFile();
    qint64 selectedTaskId() const;
    const TaskRecord *findTask(qint64 taskId) const;

    qint64 m_userId = 0;
    DataChangedCallback m_dataChanged;
    TaskRepository m_repository;
    std::vector<TaskRecord> m_tasks;

    QLineEdit *m_idSearch = nullptr;
    QComboBox *m_algorithmFilter = nullptr;
    QComboBox *m_statusFilter = nullptr;
    QComboBox *m_sortField = nullptr;
    QCheckBox *m_ascending = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_feedback = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
};
