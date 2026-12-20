#pragma once

#include <QColor>
#include <QDateTime>
#include <QString>
#include <QUuid>
#include <QVector>

struct Deadline {
    QUuid id;
    QString title;
    QDate date;
    QTime time;
    QColor color;
    int leadDays = 0;
    bool done = false;

    QDate startDate() const;
};

enum class Weather { Snow, Rain, Fire, Late, Done };

struct Forecast {
    Weather weather;
    QString text;
};

Forecast forecast(const Deadline &task, const QDateTime &now);
QDate mondayOf(QDate date);
bool loadDeadlines(const QString &path, QVector<Deadline> &tasks, QString &error);
bool saveDeadlines(const QString &path, const QVector<Deadline> &tasks, QString &error);
