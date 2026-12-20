#include "calendar.h"

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QLockFile>
#include <QPalette>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTranslator>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("Podgoraet");
    app.setApplicationDisplayName("Подгорает");
    app.setWindowIcon(QIcon(":/assets/podgoraet.png"));
    app.setOrganizationName("Podgoraet");
    QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));
    QTranslator translator;
    const auto translationDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    if (translator.load("qtbase_ru", translationDir))
        app.installTranslator(&translator);
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette palette(QColor("#f7f3ed"));
    palette.setColor(QPalette::Base, QColor("#fffdf9"));
    palette.setColor(QPalette::Highlight, QColor("#a64028"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    app.setPalette(palette);

    app.setStyleSheet(R"(
        QWidget { color:#282520; }
        QWidget { font-size:13px; }
        QDialog, QMessageBox { background:#fbf8f3; }
        QWidget#calendar { background:#f7f3ed; }
        QLabel#brand { font-size:27px; font-weight:750; color:#33241d; }
        QLabel#period { font-size:20px; font-weight:700; color:#33241d; }
        QLabel#weekNote, QLabel#legend { color:#655e58; font-size:12px; }
        QPushButton {
            background:#fffdf9; border:1px solid #dcd1c5; border-radius:8px;
            padding:7px 12px; min-height:19px; font-weight:600;
        }
        QPushButton:hover { background:#f7eee3; }
        QPushButton:pressed { background:#f0e2d5; }
        QPushButton#compactWeek:checked { background:#f8e1d3; border-color:#c77d61; color:#85321f; }
        QPushButton:focus, QToolButton:focus { border-color:#a64028; }
        QPushButton:disabled { background:#efeae3; color:#746e67; }
        QPushButton#primary { color:white; background:#a64028; border-color:#a64028; }
        QPushButton#primary:hover { background:#8d3421; }
        QPushButton#primary:focus { border-color:#562415; }
        QPushButton#primary:disabled { background:#e5cdc3; color:#68483c; border-color:#e5cdc3; }
        QPushButton[arrow="true"] { padding:0; font-size:24px; min-height:33px; }
        QWidget#dayHeader {
            background:#f1ebe2; border-bottom:1px solid #e6ddd3;
            border-top-left-radius:11px; border-top-right-radius:11px;
        }
        QWidget#dayHeader[dropTarget="true"] { background:#efc7af; }
        QWidget#dayHeader[today="true"] { background:#fbe2d3; border-color:#efb69a; }
        QWidget#dayHeader[today="true"] QLabel { color:#85321f; }
        QWidget#dayHeader[dropTarget="true"] { background:#efc7af; }
        QWidget#weekCanvas { background:#f7f3ed; }
        QScrollArea#startArea, QWidget#startViewport, QWidget#startContent { background:transparent; }
        QLabel#timeHeading { color:#655447; font-size:11px; }
        QLabel#widgetHeading { color:#33241d; font-size:16px; font-weight:700; }
        QLabel#widgetTask { color:#402d22; font-weight:700; }
        QLabel#widgetMeta { color:#574536; font-size:11px; }
        QLabel#widgetOverdue { color:#a1262e; font-size:12px; }
        QLabel#dayName { font-size:12px; font-weight:650; color:#655447; }
        QLabel#dayDate { font-size:19px; font-weight:750; color:#33241d; }
        QScrollArea { background:transparent; }
        QScrollBar:vertical { width:12px; background:transparent; margin:4px 1px; }
        QScrollBar:horizontal { height:12px; background:transparent; margin:1px 4px; }
        QScrollBar::handle:horizontal { min-width:28px; background:#c9b8a9; border-radius:3px; }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width:0; }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background:transparent; }
        QScrollBar::handle:vertical { min-height:24px; background:#c9b8a9; border-radius:3px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background:transparent; }
        QLabel#cardTime { font-size:11px; color:#49403a; font-weight:650; }
        QLabel#cardTitle { font-size:13px; font-weight:700; }
        QLabel#cardStatus { font-size:11px; font-weight:650; }
        QLabel#startMarker {
            padding:3px; border:1px dashed #d1bd9d; border-radius:6px;
            background:#fffbef; font-size:11px; color:#5f4b31;
        }
        QToolButton#toggleDone, QToolButton#removeCard {
            background:#ffffff; border:1px solid #b2ab9f; border-radius:5px;
            min-width:16px; min-height:16px; padding:0;
        }
        QToolButton#toggleDone:checked { background:#35654d; border-color:#35654d; }
        QToolButton#toggleDone:hover { border-color:#564d40; }
        QToolButton#removeCard { font-size:15px; color:#843c30; background:transparent; }
        QToolButton#removeCard:hover { color:white; background:#a64028; border-color:#a64028; }
        QLineEdit, QDateEdit, QTimeEdit, QSpinBox {
            background:#ffffff; border:1px solid #cfc1b2; border-radius:6px; padding:5px;
            selection-background-color:#a64028; selection-color:white;
        }
        QLineEdit:focus, QDateEdit:focus, QTimeEdit:focus, QSpinBox:focus { border-color:#a64028; }
        QLabel#formError, QPushButton#deleteTask { color:#a1262e; }
    )");

    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const auto path = QDir(directory).filePath("deadlines.json");
    QString readOnlyReason;
    if (directory.isEmpty() || !QDir().mkpath(directory))
        readOnlyReason = "Не удалось открыть каталог данных приложения.\n" + directory;
    QLockFile lock(path + ".lock");
    lock.setStaleLockTime(0);
    if (readOnlyReason.isEmpty() && !lock.tryLock(0)) {
        readOnlyReason = lock.error() == QLockFile::LockFailedError
            ? "Данные уже открыты в другом экземпляре приложения. Закройте его и запустите календарь заново."
            : "Нет доступа к каталогу данных приложения.\n" + directory;
    }

    Calendar window(path, readOnlyReason);
    window.show();
    return app.exec();
}
