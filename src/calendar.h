#pragma once

#include "deadlines.h"

#include <QWidget>
#include <array>
#include <memory>
#include <optional>

class DayColumn;
class DeadlineTimeline;
class TimeRuler;
class TimelineScale;
class QCloseEvent;
class QDialog;
class QLabel;
class QPushButton;
class QScrollArea;
class QShortcut;

class Calendar : public QWidget {
public:
    Calendar(QString path, QString readOnlyReason);
    ~Calendar() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    struct Move {
        QUuid id;
        QDate beforeDate;
        QTime beforeTime;
        QDate afterDate;
        QTime afterTime;
    };

    bool apply(QVector<Deadline> next);
    void showWeek(QDate day);
    void refresh();
    void updateWeather();
    void relayoutTimeline();
    void scrollToTime(QTime time);
    void edit(const QUuid &id = {});
    void remove(const QUuid &id);
    void toggle(const QUuid &id);
    void move(const QUuid &id, QDate date, QTime time);
    void undo();
    void loadExample();
    void showDesktopWidget();
    void updateDesktopWidget(const QDateTime &now);

    QString path;
    QString readOnlyReason;
    QVector<Deadline> tasks;
    QDate week;
    QDate today;
    std::array<DayColumn *, 7> days{};
    std::unique_ptr<TimelineScale> scale;
    QScrollArea *timeline = nullptr;
    TimeRuler *ruler;
    bool compactWeek = false;
    int detailScroll = 0;
    QScrollArea *weekHeader;
    QLabel *period;
    QLabel *weekNote;
    QPushButton *example;
    QPushButton *add;
    QShortcut *undoShortcut;
    std::optional<Move> lastMove;
    std::unique_ptr<QDialog> desktopWidget;
    DeadlineTimeline *desktopTasks = nullptr;
};
