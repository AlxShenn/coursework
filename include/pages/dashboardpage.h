#pragma once

#include <QWidget>

#include <functional>

using namespace std;

class DashboardPage : public QWidget {
public:
    using NavigateCallback = std::function<void(int)>;

    explicit DashboardPage(NavigateCallback navigate, QWidget *parent = nullptr);

private:
    NavigateCallback mNavigate;
};
