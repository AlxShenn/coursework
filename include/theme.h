#pragma once
#include <string>

using namespace std;

class QApplication;

class Theme {
public:
    static void apply(QApplication &application);
};
