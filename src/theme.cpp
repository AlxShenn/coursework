#include "theme.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>
#include <string>

using namespace std;

namespace {
const char *const windowColor = "#f3faf5";
const char *const panelColor = "#e7f3ea";
const char *const borderColor = "#a9cdb8";
const char *const textColor = "#17352a";
const char *const mutedColor = "#4d6b5c";
const char *const accentColor = "#357c55";
const char *const accentHoverColor = "#2c6d4b";
} // namespace

void Theme::apply(QApplication &app)
{
    QApplication::setStyle(QStyleFactory::create("Fusion"));

    QFont font = app.font();
    font.setPointSize(10);
    app.setFont(font);

    QPalette palette;
    palette.setColor(QPalette::Window, QColor(windowColor));
    palette.setColor(QPalette::WindowText, QColor(textColor));
    palette.setColor(QPalette::Base, QColor("#ffffff"));
    palette.setColor(QPalette::AlternateBase, QColor(panelColor));
    palette.setColor(QPalette::Text, QColor(textColor));
    palette.setColor(QPalette::Button, QColor(accentColor));
    palette.setColor(QPalette::ButtonText, QColor("#ffffff"));
    palette.setColor(QPalette::Highlight, QColor(accentColor));
    palette.setColor(QPalette::HighlightedText, QColor("#ffffff"));
    palette.setColor(QPalette::ToolTipBase, QColor("#fdf6d8"));
    palette.setColor(QPalette::ToolTipText, QColor(textColor));
    palette.setColor(QPalette::Link, QColor("#1f6f8b"));
    palette.setColor(QPalette::PlaceholderText, QColor("#7c9487"));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#8aa295"));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#8aa295"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#e8f2eb"));
    app.setPalette(palette);

    // Цвета подставляются в QSS один раз через arg(), вместо десятков конкатенаций.
    const QString style = QString(R"(
        QWidget { font-size: 10pt; color: %4; }
        QDialog, QMessageBox, QMenu, QMenuBar, QStatusBar, QToolTip {
          background: %1; color: %4; }
        QMenu::item { padding: 6px 22px; }
        QMenu::item:selected { background: %6; color: white; }
        QMenuBar::item:selected { background: %2; }

        QListWidget#navigation { background: %2;
          border: none; padding: 8px; }
        QListWidget#navigation::item { padding: 10px; border-radius: 6px; }
        QListWidget#navigation::item:hover { background: #d3e8db; }
        QListWidget#navigation::item:selected {
          background: %6; color: white; font-weight: bold; }

        QListWidget { background: #ffffff; border: 1px solid %3;
          border-radius: 6px; padding: 4px; }
        QListWidget::item { color: %4; padding: 8px; border-radius: 6px; }
        QListWidget::item:hover { background: %2; }
        QListWidget::item:selected { background: %6; color: white; }

        QLabel#title { font-size: 22pt; font-weight: bold; color: #1d5c40; }
        QLabel#subtitle { font-size: 14pt; font-weight: bold; color: #23654a; }
        QLabel#hint { color: %5; }

        QPushButton { background: %6; color: white;
          font-weight: bold; border: none; border-radius: 6px; padding: 7px 14px; }
        QPushButton:hover { background: %7; }
        QPushButton:pressed { background: #2a6444; }
        QPushButton:disabled { background: #c9dcd2; color: #44604f; }
        QPushButton#secondaryButton { background: #e7f3ea; color: #245b3e;
          border: 1px solid %3; }
        QPushButton#secondaryButton:hover { background: #d3e8db; }
        QPushButton#secondaryButton:pressed { background: #c7dfd0; }
        QPushButton#dangerButton { background: #faecec; color: #8b2b2b;
          border: 1px solid #e3b7b7; }
        QPushButton#dangerButton:hover { background: #f5dede; }
        QLabel#successLabel { color: #1b5e20; font-weight: bold; }
        QLabel#warningLabel, QLabel#errorLabel { color: #b00020; font-weight: bold; }

        QLineEdit, QComboBox, QSpinBox { background: #ffffff; color: %4;
          border: 1px solid %3; border-radius: 5px; padding: 5px;
          selection-background-color: %6; selection-color: white; }
        QLineEdit:focus, QComboBox:focus { border: 1px solid %6; }
        QComboBox QAbstractItemView { background: #ffffff; color: %4;
          selection-background-color: %6; selection-color: white; }

        QTableWidget { background: #ffffff; alternate-background-color: %2;
          gridline-color: #cadfd3; border: 1px solid %3;
          border-radius: 6px; }
        QTableWidget::item { color: %4; padding: 4px; }
        QTableWidget::item:selected { background: %6; color: white; }
        QHeaderView::section { background: %2; color: #1d5c40;
          padding: 6px; border: none; border-bottom: 1px solid %3; }

        QTextBrowser, QTextEdit { background: #ffffff; color: %4;
          border: 1px solid %3; border-radius: 6px; }

        QGroupBox { border: 1px solid %3; border-radius: 6px;
          margin-top: 12px; padding: 10px 8px 8px 8px; }
        QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px;
          color: #23654a; font-weight: bold; }

        QCheckBox { color: %4; spacing: 8px; }
        QCheckBox::indicator { width: 16px; height: 16px; border-radius: 3px;
          border: 1px solid %3; background: #ffffff; }
        QCheckBox::indicator:checked { background: %6;
          border: 1px solid %6; }
        QScrollBar:vertical, QScrollBar:horizontal { background: %2;
          border: none; width: 12px; height: 12px; margin: 0; }
        QScrollBar::handle { background: #b6d3c2; border-radius: 6px; }
        QScrollBar::handle:hover { background: #95bda7; }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
    )").arg(windowColor, panelColor, borderColor, textColor, mutedColor,
            accentColor, accentHoverColor);
    app.setStyleSheet(style);
}
