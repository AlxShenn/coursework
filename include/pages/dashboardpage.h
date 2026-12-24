#pragma once

#include <QWidget>

#include <functional>

class DashboardPage final : public QWidget {
public:
    using NavigateCallback = std::function<void(int)>;

    explicit DashboardPage(NavigateCallback navigate, QWidget *parent = nullptr);

private:
    NavigateCallback mNavigate;
};
