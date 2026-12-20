#include "deadlines.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>

QDate Deadline::startDate() const
{
    return !done && leadDays > 0 ? date.addDays(-leadDays) : QDate();
}

QDate mondayOf(QDate date)
{
    return date.addDays(1 - date.dayOfWeek());
}

static QString quantity(qint64 count, const QString &one, const QString &few, const QString &many)
{
    const auto last = count % 10;
    const auto pair = count % 100;
    const auto &unit = pair >= 11 && pair <= 14 ? many : last == 1 ? one
        : last >= 2 && last <= 4 ? few : many;
    return QStringLiteral("%1 %2").arg(count).arg(unit);
}

Forecast forecast(const Deadline &task, const QDateTime &now)
{
    if (task.done)
        return {Weather::Done, QStringLiteral("Сдано")};

    const QDateTime due(task.date, task.time);
    const qint64 left = now.msecsTo(due);
    constexpr qint64 hour = 3600000;
    constexpr qint64 day = 24 * hour;
    if (left < 0)
        return {Weather::Late, QStringLiteral("Просрочено")};
    const Weather weather = left > 3 * day ? Weather::Snow
        : left > day ? Weather::Rain : Weather::Fire;

    if (left >= day)
        return {weather, quantity(left / day, "день", "дня", "дней")};
    if (left >= hour)
        return {weather, quantity(left / hour, "час", "часа", "часов")};
    if (left >= 60000)
        return {weather, quantity(left / 60000, "минута", "минуты", "минут")};
    return {weather, QStringLiteral("< 1 минуты")};
}

bool loadDeadlines(const QString &path, QVector<Deadline> &tasks, QString &error)
{
    if (!QFileInfo::exists(path))
        return true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(bytes, &parseError);
    const auto root = doc.object();
    const auto items = root.value("deadlines");
    if (parseError.error != QJsonParseError::NoError || root.value("version").toDouble() != 1
        || !items.isArray()) {
        error = QStringLiteral("Файл повреждён или имеет неподдерживаемый формат.");
        return false;
    }

    QVector<Deadline> loaded;
    QSet<QUuid> ids;
    for (const auto &item : items.toArray()) {
        const auto row = item.toObject();
        const auto leadDays = row.value("leadDays").toInt(-1);
        Deadline task{
            QUuid(row.value("id").toString()), row.value("title").toString().trimmed(),
            QDate::fromString(row.value("date").toString(), Qt::ISODate),
            QTime::fromString(row.value("time").toString(), Qt::ISODate),
            QColor(row.value("color").toString()), leadDays, row.value("done").toBool()
        };
        if (task.id.isNull() || ids.contains(task.id) || task.title.isEmpty()
            || !task.date.isValid() || !task.time.isValid() || !task.color.isValid()
            || leadDays < 0 || !row.value("done").isBool()) {
            error = QStringLiteral("Некорректная запись № %1.").arg(loaded.size() + 1);
            return false;
        }
        ids.insert(task.id);
        loaded.append(task);
    }
    tasks = std::move(loaded);
    return true;
}

bool saveDeadlines(const QString &path, const QVector<Deadline> &tasks, QString &error)
{
    QJsonArray rows;
    for (const auto &task : tasks) {
        rows.append(QJsonObject{
            {"id", task.id.toString(QUuid::WithoutBraces)}, {"title", task.title},
            {"date", task.date.toString(Qt::ISODate)}, {"time", task.time.toString(Qt::ISODate)},
            {"color", task.color.name()}, {"leadDays", task.leadDays}, {"done", task.done}
        });
    }
    const auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"deadlines", rows}}).toJson();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}
