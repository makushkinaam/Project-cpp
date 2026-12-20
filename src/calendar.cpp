#include "calendar.h"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QDateEdit>
#include <QDataStream>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDrag>
#include <QDropEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStyle>
#include <QIcon>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointer>
#include <QSpinBox>
#include <QRegularExpressionValidator>
#include <QWheelEvent>
#include <QTimer>
#include <QToolButton>
#include <algorithm>
#include <functional>
#include <utility>
#include <cmath>
#include <numeric>

namespace {

const QLocale russian(QLocale::Russian, QLocale::Russia);
constexpr auto mimeType = "application/x-local-podgoraet-deadline";
const QStringList weekdays{"Понедельник", "Вторник", "Среда", "Четверг",
                           "Пятница", "Суббота", "Воскресенье"};

QIcon weatherIcon(Weather weather, const QColor &color)
{
    QPixmap pixmap(36, 36);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath shape;
    switch (weather) {
    case Weather::Snow:
        for (int i = 0; i < 3; ++i) {
            p.save();
            p.translate(9, 9);
            p.rotate(i * 60);
            p.drawLine(QPointF(0, -6.5), QPointF(0, 6.5));
            for (int direction : {-1, 1}) {
                p.drawLine(QPointF(0, direction * 4.5), QPointF(-2, direction * 6));
                p.drawLine(QPointF(0, direction * 4.5), QPointF(2, direction * 6));
            }
            p.restore();
        }
        break;
    case Weather::Rain:
        shape.moveTo(9, 2);
        shape.cubicTo(8, 5, 4, 8, 4, 11);
        shape.cubicTo(4, 17, 14, 17, 14, 11);
        shape.cubicTo(14, 8, 10, 5, 9, 2);
        p.drawPath(shape);
        break;
    case Weather::Fire:
        shape.moveTo(9, 2);
        shape.cubicTo(9, 6, 14, 6, 14, 11);
        shape.cubicTo(14, 17, 4, 17, 4, 11);
        shape.cubicTo(4, 9, 5, 7, 6, 6);
        shape.cubicTo(6, 9, 9, 9, 9, 2);
        p.drawPath(shape);
        break;
    case Weather::Late:
        p.drawEllipse(QRectF(2, 2, 14, 14));
        p.drawLine(QPointF(9, 5.5), QPointF(9, 9.5));
        p.drawPoint(QPointF(9, 12.5));
        break;
    case Weather::Done:
        shape.moveTo(3.5, 9);
        shape.lineTo(7.5, 13);
        shape.lineTo(14.5, 5.5);
        p.drawPath(shape);
        break;
    }
    return QIcon(pixmap);
}

QColor wash(QColor color, int strength)
{
    return QColor(255 - (255 - color.red()) * strength / 100,
                  255 - (255 - color.green()) * strength / 100,
                  255 - (255 - color.blue()) * strength / 100);
}

QLabel *label(const QString &text, const QString &name = {}, QWidget *parent = nullptr)
{
    auto *result = new QLabel(text, parent);
    result->setObjectName(name);
    result->setTextFormat(Qt::PlainText);
    return result;
}

constexpr int cardHeight = 65;
constexpr int minTrackWidth = 129;

class ClockField : public QLineEdit {
public:
    explicit ClockField(QTime time) : QLineEdit(time.toString("HH:mm"))
    {
        setObjectName("clockField");
        setAccessibleName("Время сдачи");
        setMaxLength(5);
        setValidator(new QRegularExpressionValidator(
            QRegularExpression(QStringLiteral("(?:[0-9]{0,4}|[0-9]{1,2}:[0-9]{0,2})")), this));
        setCursorPosition(text().size());
    }

    QTime time() const
    {
        QString value = text();
        if (!value.contains(':') && (value.size() == 3 || value.size() == 4))
            value.insert(value.size() - 2, ':');
        return QTime::fromString(value, "h:mm");
    }

    void step(int direction)
    {
        const auto current = time();
        const int colon = text().indexOf(':');
        const bool hours = colon > 0 && cursorPosition() <= colon && selectedText().size() <= 2;
        const auto next = (current.isValid() ? current : QTime(0, 0)).addSecs(direction * (hours ? 3600 : 60));
        setText(next.toString("HH:mm"));
        setSelection(hours ? 0 : 3, 2);
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
            step(event->key() == Qt::Key_Up ? 1 : -1);
            event->accept();
            return;
        }
        QLineEdit::keyPressEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (hasFocus() && event->angleDelta().y() != 0) {
            step(event->angleDelta().y() > 0 ? 1 : -1);
            event->accept();
        } else {
            event->ignore();
        }
    }
};

class ClockEdit : public QWidget {
public:
    explicit ClockEdit(QTime time)
    {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(4);
        field = new ClockField(time);
        row->addWidget(field, 1);
        setFocusProxy(field);
        for (const int step : {1, -1}) {
            auto *arrow = new QToolButton;
            arrow->setObjectName("clockStep");
            arrow->setArrowType(step > 0 ? Qt::UpArrow : Qt::DownArrow);
            arrow->setAccessibleName(step > 0 ? "Увеличить время" : "Уменьшить время");
            arrow->setToolTip(arrow->accessibleName());
            arrow->setFocusPolicy(Qt::NoFocus);
            arrow->setAutoRepeat(true);
            connect(arrow, &QToolButton::clicked, this, [this, step] { field->step(step); });
            row->addWidget(arrow);
        }
    }

    QTime time() const { return field->time(); }

private:
    ClockField *field;
};

class Card : public QWidget {
public:
    Card(const Deadline &task, bool editable, std::function<void()> edit,
         std::function<void()> toggle, std::function<void()> remove, QWidget *parent)
        : QWidget(parent), task(task), editable(editable), edit(std::move(edit)), remove(std::move(remove))
    {
        setObjectName("deadlineCard");
        setProperty("taskId", task.id);
        setToolTip("<qt>" + task.title.toHtmlEscaped() + "</qt>");
        setAttribute(Qt::WA_StyledBackground);
        setFixedHeight(cardHeight);
        setStyleSheet(QStringLiteral(
            "QWidget#deadlineCard {background:%1; border:1px solid %2;"
            "border-left:3px solid %3; border-radius:9px;}")
            .arg(wash(task.color, 24).name(), wash(task.color, 38).name(), task.color.name()));
        if (editable) {
            setFocusPolicy(Qt::StrongFocus);
            setCursor(Qt::OpenHandCursor);
        }
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(8, 3, 5, 4);
        layout->setSpacing(1);

        auto *row = new QHBoxLayout;
        row->setSpacing(2);
        row->addWidget(label(task.time.toString("HH:mm"), "cardTime"));
        row->addStretch();
        auto *check = new QToolButton;
        check->setObjectName("toggleDone");
        check->setIcon(weatherIcon(Weather::Done, task.done ? QColor("#ffffff") : QColor("#455248")));
        check->setIconSize(QSize(16, 16));
        check->setCheckable(true);
        check->setChecked(task.done);
        check->setEnabled(editable);
        const QString action = task.done ? "Снова открыть" : "Отметить сданным";
        check->setAccessibleName(action);
        check->setToolTip(action);
        connect(check, &QToolButton::clicked, this, [toggle = std::move(toggle)] { toggle(); });
        row->addWidget(check);
        auto *erase = new QToolButton;
        erase->setObjectName("removeCard");
        erase->setText("×");
        erase->setAccessibleName("Удалить дедлайн");
        erase->setToolTip("Удалить дедлайн");
        erase->setEnabled(editable);
        connect(erase, &QToolButton::clicked, this, [this] { this->remove(); });
        row->addWidget(erase);
        layout->addLayout(row);

        title = label(task.title, "cardTitle");
        title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(title);

        auto *status = new QHBoxLayout;
        status->setSpacing(4);
        statusIcon = label({});
        statusIcon->setFixedSize(16, 16);
        statusText = label({}, "cardStatus");
        statusText->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        status->addWidget(statusIcon);
        status->addWidget(statusText, 1);
        layout->addLayout(status);
        setAccessibleName(task.title);
        for (auto *text : findChildren<QLabel *>())
            text->setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void setCompact(bool compact, int height)
    {
        layout()->setContentsMargins(8, compact ? 1 : 3, 5, compact ? 2 : 4);
        layout()->setSpacing(compact ? 0 : 1);
        setFixedHeight(height);
    }

    void updateForecast(const QDateTime &now)
    {
        const auto info = forecast(task, now);
        const std::array<QColor, 5> colors{QColor("#2f597e"), QColor("#254bb0"),
            QColor("#9e4015"), QColor("#a1262e"), QColor("#286044")};
        const auto &color = colors.at(static_cast<size_t>(info.weather));
        statusIcon->setPixmap(weatherIcon(info.weather, color).pixmap(QSize(16, 16), devicePixelRatioF()));
        statusText->setStyleSheet(QStringLiteral("color:%1").arg(color.name()));
        statusText->setText(info.text);
        setAccessibleDescription(task.time.toString("HH:mm") + " · " + info.text);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        title->setText(title->fontMetrics().elidedText(task.title, Qt::ElideRight, width() - 15));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (editable && event->button() == Qt::LeftButton) {
            press = event->position().toPoint();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!editable || !event->buttons().testFlag(Qt::LeftButton)
            || (event->position().toPoint() - press).manhattanLength() < QApplication::startDragDistance())
            return;
        auto *drag = new QDrag(this);
        auto *mime = new QMimeData;
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << task.id << press.y() << y();
        mime->setData(mimeType, payload);
        drag->setMimeData(mime);
        drag->setPixmap(grab());
        drag->setHotSpot(press);
        setCursor(Qt::ClosedHandCursor);
        const QPointer<Card> source(this);
        drag->exec(Qt::MoveAction);
        if (source)
            source->setCursor(Qt::OpenHandCursor);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (editable && event->button() == Qt::LeftButton) {
            requestEdit();
            event->accept();
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (editable && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
            requestEdit();
            event->accept();
            return;
        }
        if (editable && (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)) {
            remove();
            event->accept();
            return;
        }
        QWidget::keyPressEvent(event);
    }

private:
    void requestEdit()
    {
        QTimer::singleShot(0, this, edit);
    }

    Deadline task;
    bool editable;
    std::function<void()> edit;
    std::function<void()> remove;
    QPoint press;
    QLabel *title;
    QLabel *statusIcon;
    QLabel *statusText;
};

bool confirmRemoval(QWidget *parent)
{
    QMessageBox confirm(QMessageBox::Question, "Удаление дедлайна",
        "Удалить задачу из календаря?", QMessageBox::NoButton, parent);
    auto *yes = confirm.addButton("Удалить", QMessageBox::DestructiveRole);
    auto *no = confirm.addButton("Отмена", QMessageBox::RejectRole);
    confirm.setDefaultButton(no);
    confirm.exec();
    return confirm.clickedButton() == yes;
}

class Editor : public QDialog {
public:
    Editor(Deadline task, bool existing, QWidget *parent)
        : QDialog(parent), result(std::move(task))
    {
        setWindowTitle(existing ? "Редактирование дедлайна" : "Новый дедлайн");
        setMinimumWidth(405);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(22, 18, 22, 18);
        layout->setSpacing(14);
        auto *form = new QFormLayout;
        form->setSpacing(10);
        layout->addLayout(form);

        title = new QLineEdit(result.title);
        title->setObjectName("taskTitle");
        title->setPlaceholderText("Например, отправить отчёт");
        date = new QDateEdit(result.date);
        date->setObjectName("dueDate");
        date->setDisplayFormat("dd.MM.yyyy");
        date->setCalendarPopup(true);
        date->setMinimumDate(QDate(100, 1, 1));
        date->setMaximumDate(QDate(9999, 12, 31));
        time = new ClockEdit(result.time);
        time->setObjectName("dueTime");

        auto *color = new QPushButton("Выбрать цвет");
        color->setObjectName("pickColor");
        auto showColor = [this, color] {
            color->setStyleSheet(QStringLiteral("background:%1; border-color:%2")
                .arg(wash(result.color, 28).name(), result.color.name()));
        };
        showColor();
        connect(color, &QPushButton::clicked, this, [this, showColor] {
            const auto picked = QColorDialog::getColor(result.color, this, "Цвет дедлайна",
                                                       QColorDialog::DontUseNativeDialog);
            if (picked.isValid()) {
                result.color = picked;
                showColor();
            }
        });

        auto *leadEnabled = new QCheckBox("Показывать отметку");
        leadEnabled->setObjectName("enableLead");
        leadEnabled->setChecked(result.leadDays > 0);
        lead = new QSpinBox;
        lead->setObjectName("leadDays");
        lead->setRange(1, QDate(100, 1, 1).daysTo(QDate(9999, 12, 31)));
        lead->setValue(std::max(1, result.leadDays));
        lead->setEnabled(leadEnabled->isChecked());
        connect(leadEnabled, &QCheckBox::toggled, lead, &QSpinBox::setEnabled);
        auto *leadRow = new QHBoxLayout;
        leadRow->addWidget(leadEnabled);
        leadRow->addWidget(lead);
        form->addRow("Название", title);
        form->addRow("Дата сдачи", date);
        form->addRow("Время сдачи", time);
        form->addRow("Цвет", color);
        form->addRow("Начать за N дней", leadRow);

        auto *error = label({}, "formError");
        error->hide();
        layout->addWidget(error);
        auto *buttons = new QDialogButtonBox;
        auto *save = buttons->addButton("Сохранить", QDialogButtonBox::AcceptRole);
        save->setObjectName("primary");
        auto *cancel = buttons->addButton("Отмена", QDialogButtonBox::RejectRole);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(save, &QPushButton::clicked, this, [this, error, leadEnabled] {
            result.title = title->text().trimmed();
            if (result.title.isEmpty()) {
                error->setText("Введите название задачи.");
                error->show();
                title->setFocus();
                return;
            }
            if (!time->time().isValid()) {
                error->setText("Введите время в формате ЧЧ:ММ.");
                error->show();
                time->setFocus();
                return;
            }
            if (!QDateTime(date->date(), time->time()).isValid()) {
                error->setText("Это местное время недоступно. Укажите другое время.");
                error->show();
                time->setFocus();
                return;
            }
            result.date = date->date();
            result.time = time->time();
            result.leadDays = leadEnabled->isChecked() ? lead->value() : 0;
            accept();
        });
        if (existing) {
            auto *remove = buttons->addButton("Удалить", QDialogButtonBox::DestructiveRole);
            remove->setObjectName("deleteTask");
            connect(remove, &QPushButton::clicked, this, [this] {
                if (confirmRemoval(this))
                    done(Deleted);
            });
        }
        layout->addWidget(buttons);
        save->setDefault(true);
        title->setFocus();
        title->selectAll();
    }

    enum { Deleted = 2 };
    Deadline result;

private:
    QLineEdit *title;
    QDateEdit *date;
    ClockEdit *time;
    QSpinBox *lead;
};

} // namespace

class TimelineScale {
public:
    using Hours = std::array<int, 24>;
    static constexpr int top = 13;
    static constexpr int compactCardHeight = 55;
    static constexpr int compactCardGap = 2;

    void configure(bool compactMode, int viewportHeight, const Hours &rows)
    {
        compact = compactMode;
        Hours heights;
        heights.fill(82);
        if (compact) {
            for (size_t hour = 0; hour < rows.size(); ++hour)
                heights[hour] = 4 + rows[hour] * (compactCardHeight + compactCardGap);
            const int required = std::accumulate(heights.begin(), heights.end(), top + bottomPadding());
            const int spare = std::max(0, viewportHeight - required);
            for (size_t hour = 0; hour < heights.size(); ++hour)
                heights[hour] += spare / 24 + (int(hour) < spare % 24 ? 1 : 0);
        }
        boundaries.front() = top;
        std::partial_sum(heights.begin(), heights.end(), boundaries.begin() + 1);
        for (auto bound = boundaries.begin() + 1; bound != boundaries.end(); ++bound)
            *bound += top;
    }

    int hourY(int hour) const { return boundaries.at(hour); }
    int height() const { return boundaries.back() + bottomPadding(); }
    bool isCompact() const { return compact; }

    int yForTime(QTime time) const
    {
        const int hour = time.hour();
        const double fraction = (time.msecsSinceStartOfDay() % 3600000) / 3600000.0;
        return hourY(hour) + qRound(fraction * (hourY(hour + 1) - hourY(hour)));
    }

    QTime timeAtY(int y) const
    {
        if (y <= boundaries.front())
            return QTime(0, 0);
        if (y >= boundaries.back())
            return QTime(23, 55);
        const int hour = int(std::upper_bound(boundaries.begin(), boundaries.end(), y) - boundaries.begin()) - 1;
        const double fraction = double(y - hourY(hour)) / (hourY(hour + 1) - hourY(hour));
        const int minutes = std::min(1435, hour * 60 + qRound(fraction * 12) * 5);
        return QTime(0, 0).addSecs(minutes * 60);
    }

private:
    int bottomPadding() const { return compact ? 12 : 62; }
    std::array<int, 25> boundaries{};
    bool compact = false;
};

class TimeRuler : public QWidget {
public:
    explicit TimeRuler(const TimelineScale &scale) : scale(scale)
    {
        setObjectName("timeRuler");
        setFixedWidth(55);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor("#f1ebe2"));
        p.setPen(QColor("#655447"));
        int previousLabel = -20;
        for (int hour = 0; hour <= 24; ++hour) {
            const int y = scale.hourY(hour);
            p.drawLine(width() - 5, y, width() - 1, y);
            if (y - previousLabel >= 15 && (hour == 24 || scale.hourY(24) - y >= 15)) {
                const auto time = QStringLiteral("%1:00").arg(hour, 2, 10, QLatin1Char('0'));
                p.drawText(QRect(0, y - 9, width() - 9, 18), Qt::AlignRight | Qt::AlignVCenter, time);
                previousLabel = y;
            }
        }
    }

private:
    const TimelineScale &scale;
};

class DayColumn : public QWidget {
public:
    using MoveHandler = std::function<void(const QUuid &, QDate, QTime)>;

    DayColumn(MoveHandler move, QScrollArea *timeline, const TimelineScale &scale, bool editable)
        : move(std::move(move)), timeline(timeline), scale(scale)
    {
        setObjectName("dayColumn");
        setAcceptDrops(editable);

        heading = new QWidget;
        heading->setObjectName("dayHeader");
        heading->setAttribute(Qt::WA_StyledBackground);
        heading->setAcceptDrops(editable);
        heading->installEventFilter(this);
        auto *head = new QVBoxLayout(heading);
        head->setContentsMargins(10, 7, 8, 7);
        head->setSpacing(2);
        dayName = label({}, "dayName");
        dateLabel = label({}, "dayDate");
        head->addWidget(dayName);
        head->addWidget(dateLabel);
        markers = new QScrollArea;
        markers->setObjectName("startArea");
        markers->viewport()->setObjectName("startViewport");
        markers->viewport()->setAutoFillBackground(false);
        markers->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        markers->setFrameShape(QFrame::NoFrame);
        markers->setWidgetResizable(true);
        markers->setFixedHeight(49);
        markers->setFocusPolicy(Qt::NoFocus);
        auto *box = new QWidget;
        box->setObjectName("startContent");
        starts = new QVBoxLayout(box);
        starts->setContentsMargins(0, 0, 0, 0);
        starts->setSpacing(2);
        starts->setAlignment(Qt::AlignTop);
        markers->setWidget(box);
        box->setAutoFillBackground(false);
        head->addWidget(markers);
    }

    QWidget *header() const { return heading; }

    void setDay(QDate day, QDate today)
    {
        date = day;
        setProperty("date", day);
        heading->setProperty("date", day);
        dayName->setText(weekdays.at(day.dayOfWeek() - 1));
        dateLabel->setText(russian.toString(day, "d MMM").remove('.'));
        const bool current = day == today;
        heading->setProperty("today", current);
        dateLabel->setAccessibleDescription(current ? "Сегодня" : QString());
        setAccessibleName(russian.toString(day, "dddd, d MMMM yyyy"));
        highlight(false);
    }

    void clear()
    {
        while (auto *item = starts->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        for (const auto &position : cards) {
            position.card->hide();
            position.card->deleteLater();
        }
        cards.clear();
        laneEnds.clear();
    }

    void addCard(const Deadline &task, bool editable, std::function<void()> edit,
                 std::function<void()> toggle, std::function<void()> remove)
    {
        auto *card = new Card(task, editable, std::move(edit), std::move(toggle), std::move(remove), this);
        cards.append({card, task.time});
    }

    TimelineScale::Hours hourCounts() const
    {
        TimelineScale::Hours counts{};
        for (const auto &position : cards)
            ++counts[position.time.hour()];
        return counts;
    }

    void showStartMarkers(bool visible) { markers->setVisible(visible); }

    void addStart(const QString &title)
    {
        auto *marker = label("Начать: " + title, "startMarker");
        marker->setToolTip("<qt>" + marker->text().toHtmlEscaped() + "</qt>");
        marker->setWordWrap(true);
        marker->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        starts->addWidget(marker);
    }

    void arrange()
    {
        laneEnds.clear();
        TimelineScale::Hours rows{};
        for (auto &position : cards) {
            if (scale.isCompact()) {
                const int hour = position.time.hour();
                position.y = scale.hourY(hour) + 2
                    + rows[hour]++ * (TimelineScale::compactCardHeight + TimelineScale::compactCardGap);
                position.lane = 0;
            } else {
                position.y = scale.yForTime(position.time);
                int lane = 0;
                while (lane < laneEnds.size() && laneEnds[lane] > position.y)
                    ++lane;
                if (lane == laneEnds.size())
                    laneEnds.append(0);
                laneEnds[lane] = position.y + cardHeight + 3;
                position.lane = lane;
            }
        }
        const int minimumWidth = scale.isCompact() ? 111 : trackCount() * minTrackWidth;
        heading->setMinimumWidth(minimumWidth);
        setMinimumWidth(minimumWidth);
        placeCards();
        update();
    }

    void updateForecast(const QDateTime &now)
    {
        for (const auto &position : cards)
            position.card->updateForecast(now);
        currentTime = now.date() == date ? now.time() : QTime();
        update();
    }

protected:
    void resizeEvent(QResizeEvent *) override { placeCards(); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor("#fffdf9"));
        p.setPen(QColor("#e9dfd4"));
        for (int hour = 0; hour <= 24; ++hour) {
            const int y = scale.hourY(hour);
            p.drawLine(0, y, width(), y);
        }
        p.drawLine(width() - 1, 0, width() - 1, height());
        if (currentTime.isValid()) {
            p.setPen(QColor("#c25b39"));
            const int y = scale.yForTime(currentTime);
            p.drawLine(0, y, width(), y);
        }
        if (preview >= 0) {
            p.setPen(QPen(QColor("#a64028"), 2, Qt::DashLine));
            p.drawLine(0, preview, width(), preview);
        }
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != heading)
            return QWidget::eventFilter(watched, event);
        switch (event->type()) {
        case QEvent::DragEnter:
            dragEnterEvent(static_cast<QDragEnterEvent *>(event));
            return event->isAccepted();
        case QEvent::DragMove: {
            auto *drag = static_cast<QDragMoveEvent *>(event);
            if (!drag->mimeData()->hasFormat(mimeType))
                return false;
            drag->acceptProposedAction();
            return true;
        }
        case QEvent::DragLeave:
            dragLeaveEvent(static_cast<QDragLeaveEvent *>(event));
            return true;
        case QEvent::Drop:
            finishDrop(static_cast<QDropEvent *>(event), true);
            return event->isAccepted();
        default:
            return QWidget::eventFilter(watched, event);
        }
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasFormat(mimeType)) {
            highlight(true);
            event->acceptProposedAction();
        }
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (!event->mimeData()->hasFormat(mimeType))
            return;
        const QPoint pos = event->position().toPoint();
        const int viewportY = mapTo(timeline->viewport(), pos).y();
        auto *scrollbar = timeline->verticalScrollBar();
        const int edge = 28;
        int offset = 0;
        if (viewportY < edge)
            offset = -10;
        else if (viewportY > timeline->viewport()->height() - edge)
            offset = 10;
        const int before = scrollbar->value();
        scrollbar->setValue(before + offset);
        const auto info = dragData(event->mimeData());
        const int y = pos.y() + scrollbar->value() - before - info.hotspot;
        preview = std::abs(y - info.origin) <= 4 ? info.origin : scale.yForTime(scale.timeAtY(y));
        update();
        event->acceptProposedAction();
    }

    void dragLeaveEvent(QDragLeaveEvent *) override
    {
        highlight(false);
    }

    void dropEvent(QDropEvent *event) override { finishDrop(event, false); }

private:
    struct Position { Card *card; QTime time; int y = 0; int lane = 0; };
    struct DragData { QUuid id; int hotspot = 0; int origin = 0; };

    static DragData dragData(const QMimeData *mime)
    {
        QDataStream stream(mime->data(mimeType));
        DragData info;
        stream >> info.id >> info.hotspot >> info.origin;
        return stream.status() == QDataStream::Ok ? info : DragData{};
    }

    void finishDrop(QDropEvent *event, bool onHeader)
    {
        highlight(false);
        const auto info = dragData(event->mimeData());
        if (info.id.isNull())
            return;
        const int y = qRound(event->position().y()) - info.hotspot;
        const auto time = onHeader || std::abs(y - info.origin) <= 4 ? QTime() : scale.timeAtY(y);
        const auto target = date;
        event->acceptProposedAction();
        QTimer::singleShot(0, this, [this, info, target, time] { move(info.id, target, time); });
    }

    void highlight(bool active)
    {
        heading->setProperty("dropTarget", active);
        heading->style()->unpolish(heading);
        heading->style()->polish(heading);
        heading->update();
        if (!active) {
            preview = -1;
            update();
        }
    }

    int trackCount() const { return std::max(1, int(laneEnds.size())); }

    void placeCards()
    {
        const int trackWidth = width() / trackCount();
        const int height = scale.isCompact() ? TimelineScale::compactCardHeight : cardHeight;
        for (const auto &position : cards) {
            position.card->setCompact(scale.isCompact(), height);
            position.card->setGeometry(position.lane * trackWidth + 3, position.y,
                                       trackWidth - 7, height);
            position.card->show();
        }
    }

    QDate date;
    MoveHandler move;
    QScrollArea *timeline;
    const TimelineScale &scale;
    QWidget *heading;
    QLabel *dayName;
    QLabel *dateLabel;
    QScrollArea *markers;
    QVBoxLayout *starts;
    QVector<Position> cards;
    QVector<int> laneEnds;
    int preview = -1;
    QTime currentTime;
};

class DeadlineTimeline : public QWidget {
public:
    DeadlineTimeline()
    {
        setObjectName("desktopTimeline");
        setMinimumWidth(310);
    }

    void updateTasks(const QVector<const Deadline *> &tasks, const QDateTime &now, int overdue)
    {
        for (auto *child : findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
            child->hide();
            child->deleteLater();
        }
        rows.clear();
        today = now.date();
        spanDays = tasks.isEmpty() ? 7 : std::max<qint64>(7, today.daysTo(tasks.back()->date) + 1);
        footer = nullptr;

        for (const auto *task : tasks) {
            const auto status = forecast(*task, now);
            auto *details = new QWidget(this);
            auto *detailLayout = new QHBoxLayout(details);
            detailLayout->setContentsMargins(0, 0, 0, 0);
            detailLayout->setSpacing(7);
            auto *icon = label({});
            icon->setPixmap(weatherIcon(status.weather, QColor("#5e372a")).pixmap(16));
            detailLayout->addWidget(icon);
            auto *description = new QVBoxLayout;
            description->setContentsMargins(0, 0, 0, 0);
            description->setSpacing(0);
            auto *title = label(task->title, "widgetTask");
            title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            title->setAccessibleName(task->title);
            description->addWidget(title);
            const auto due = russian.toString(task->date, "d MMM") + " · "
                + task->time.toString("HH:mm") + " · " + status.text;
            description->addWidget(label(due, "widgetMeta"));
            detailLayout->addLayout(description, 1);

            auto *bar = new QWidget(this);
            bar->setObjectName("deadlineBar");
            bar->setAttribute(Qt::WA_StyledBackground);
            bar->setProperty("dueDate", task->date);
            bar->setStyleSheet(QStringLiteral(
                "QWidget#deadlineBar {background:%1; border:1px solid %2; border-radius:4px;}")
                .arg(wash(task->color, 72).name(), wash(task->color, 93).name()));
            const QString tooltip = "<qt>" + task->title.toHtmlEscaped() + "<br>" + due.toHtmlEscaped() + "</qt>";
            bar->setToolTip(tooltip);
            details->setToolTip(tooltip);
            rows.append({details, title, bar, task->title, today.daysTo(task->date) + 1});
        }

        if (overdue > 0) {
            footer = label(QStringLiteral("Просрочено: %1").arg(overdue), "widgetOverdue", this);
        } else if (rows.isEmpty()) {
            footer = label("Открытых дедлайнов пока нет.", "widgetEmpty", this);
        }

        setFixedHeight((rows.isEmpty() ? 0 : axisHeight + int(rows.size()) * rowHeight) + (footer ? 23 : 0));
        placeRows();
    }

protected:
    void resizeEvent(QResizeEvent *) override { placeRows(); }

    void paintEvent(QPaintEvent *) override
    {
        if (rows.isEmpty())
            return;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor muted("#655447");
        const QString first = "Сегодня";
        const QString last = russian.toString(today.addDays(spanDays - 1), "d.MM");
        const int firstWidth = fontMetrics().horizontalAdvance(first);
        const int lastWidth = fontMetrics().horizontalAdvance(last);
        const int step = std::max(1, int((spanDays + 4) / 5));
        painter.setPen(muted);
        painter.drawText(QRect(0, 0, firstWidth + 2, 17), Qt::AlignVCenter | Qt::AlignLeft, first);
        painter.drawText(QRect(width() - lastWidth - 2, 0, lastWidth + 2, 17),
                         Qt::AlignVCenter | Qt::AlignRight, last);
        QVector<int> ticks;
        for (int day = step; day < spanDays - 1; day += step) {
            const QString tick = russian.toString(today.addDays(day), "d.MM");
            const int tickWidth = fontMetrics().horizontalAdvance(tick);
            const int x = xAt(day + 1);
            const int left = x - tickWidth / 2;
            if (left > firstWidth + 5 && left + tickWidth + 5 < width() - lastWidth) {
                ticks.append(x);
                painter.drawText(QRect(left, 0, tickWidth + 2, 17), Qt::AlignVCenter | Qt::AlignLeft, tick);
            }
        }

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#ede5db"));
        for (int row = 0; row < rows.size(); ++row) {
            const int y = axisHeight + row * rowHeight + railTop;
            painter.drawRoundedRect(QRect(0, y, width(), railHeight), 4, 4);
        }
        painter.setPen(QColor("#cdbfac"));
        painter.drawLine(0, 19, width(), 19);
        painter.drawLine(0, 19, 0, 23);
        painter.drawLine(width() - 1, 19, width() - 1, 23);
        for (const int x : ticks) {
            painter.drawLine(x, 19, x, 23);
            for (int row = 0; row < rows.size(); ++row) {
                const int y = axisHeight + row * rowHeight + railTop;
                painter.drawLine(x, y + 1, x, y + railHeight - 2);
            }
        }
    }

private:
    struct Row {
        QWidget *details;
        QLabel *title;
        QWidget *bar;
        QString name;
        qint64 days;
    };

    int xAt(double days) const { return qRound(days * width() / spanDays); }

    void placeRows()
    {
        for (int i = 0; i < rows.size(); ++i) {
            const auto &row = rows[i];
            const int top = axisHeight + i * rowHeight;
            row.title->setText(row.title->fontMetrics().elidedText(row.name, Qt::ElideRight, width() - 23));
            row.details->setGeometry(0, top, width(), railTop - 2);
            row.bar->setGeometry(0, top + railTop, std::max(2, xAt(row.days)), railHeight);
            row.details->show();
            row.bar->show();
        }
        if (footer) {
            footer->setGeometry(0, height() - 23, width(), 23);
            footer->show();
        }
        update();
    }

    static constexpr int axisHeight = 29;
    static constexpr int rowHeight = 50;
    static constexpr int railTop = 34;
    static constexpr int railHeight = 9;
    QDate today;
    qint64 spanDays = 7;
    QVector<Row> rows;
    QLabel *footer = nullptr;
};

Calendar::Calendar(QString path, QString readOnlyReason)
    : path(std::move(path)), readOnlyReason(std::move(readOnlyReason)),
      week(mondayOf(QDate::currentDate())), today(QDate::currentDate()),
      scale(std::make_unique<TimelineScale>())
{
    setObjectName("calendar");
    setAttribute(Qt::WA_StyledBackground);
    setWindowTitle("Подгорает");
    resize(1190, 690);
    setMinimumSize(900, 510);
    QString error;
    if (this->readOnlyReason.isEmpty() && !loadDeadlines(this->path, tasks, error)) {
        this->readOnlyReason = "Не удалось прочитать задачи. Исходный файл сохранён.\n\n"
            + error + "\n" + this->path;
    }
    const bool editable = this->readOnlyReason.isEmpty();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 18, 22, 20);
    layout->setSpacing(14);
    auto *masthead = new QHBoxLayout;
    auto *brand = new QHBoxLayout;
    brand->setSpacing(8);
    auto *flame = label({});
    flame->setPixmap(weatherIcon(Weather::Fire, QColor("#c64c29")).pixmap(26));
    brand->addWidget(flame);
    brand->addWidget(label("Подгорает", "brand"));
    masthead->addLayout(brand);
    masthead->addStretch();
    example = new QPushButton("Загрузить пример");
    example->setObjectName("loadExample");
    example->setVisible(editable && !QFileInfo::exists(this->path));
    connect(example, &QPushButton::clicked, this, &Calendar::loadExample);
    masthead->addWidget(example);
    auto *widgetButton = new QPushButton("Виджет");
    widgetButton->setObjectName("openDesktopWidget");
    connect(widgetButton, &QPushButton::clicked, this, &Calendar::showDesktopWidget);
    masthead->addWidget(widgetButton);
    add = new QPushButton("＋  Добавить дедлайн");
    add->setObjectName("primary");
    add->setEnabled(editable);
    connect(add, &QPushButton::clicked, this, [this] { edit(); });
    masthead->addWidget(add);
    layout->addLayout(masthead);

    auto *toolbar = new QHBoxLayout;
    auto *navigation = new QHBoxLayout;
    navigation->setSpacing(5);
    auto *prev = new QPushButton("‹");
    auto *next = new QPushButton("›");
    for (auto *arrow : {prev, next}) {
        arrow->setProperty("arrow", true);
        arrow->setFixedWidth(37);
        navigation->addWidget(arrow);
    }
    prev->setObjectName("previousWeek");
    next->setObjectName("nextWeek");
    prev->setAccessibleName("Предыдущая неделя");
    next->setAccessibleName("Следующая неделя");
    prev->setToolTip(prev->accessibleName());
    next->setToolTip(next->accessibleName());
    connect(prev, &QPushButton::clicked, this, [this] { showWeek(week.addDays(-7)); });
    connect(next, &QPushButton::clicked, this, [this] { showWeek(week.addDays(7)); });
    auto *current = new QPushButton("Сегодня");
    current->setObjectName("goToday");
    connect(current, &QPushButton::clicked, this, [this] {
        showWeek(QDate::currentDate());
        scrollToTime(QTime(std::max(0, QTime::currentTime().hour() - 2), 0));
    });
    navigation->addWidget(current);
    toolbar->addLayout(navigation);
    toolbar->addSpacing(8);
    period = label({}, "period");
    toolbar->addWidget(period);
    toolbar->addStretch();
    weekNote = label({}, "weekNote");
    toolbar->addWidget(weekNote);
    auto *compact = new QPushButton("Сжать часы");
    compact->setObjectName("compactWeek");
    compact->setCheckable(true);
    compact->setToolTip("Сжать пустые часы, чтобы увидеть дедлайны всей недели");
    toolbar->addWidget(compact);
    connect(compact, &QPushButton::toggled, this, [this](bool enabled) {
        if (enabled)
            detailScroll = timeline->verticalScrollBar()->value();
        compactWeek = enabled;
        relayoutTimeline();
        timeline->verticalScrollBar()->setValue(enabled ? 0 : detailScroll);
    });
    layout->addLayout(toolbar);

    auto *headerArea = new QScrollArea;
    headerArea->setFrameShape(QFrame::NoFrame);
    headerArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    headerArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    headerArea->setWidgetResizable(true);
    headerArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    weekHeader = headerArea;
    auto *headerContent = new QWidget;
    headerContent->setObjectName("weekCanvas");
    headerContent->setAttribute(Qt::WA_StyledBackground);
    auto *headers = new QHBoxLayout(headerContent);
    headers->setContentsMargins(0, 0, 0, 0);
    headers->setSpacing(0);
    auto *allDay = label("Время", "timeHeading");
    allDay->setAlignment(Qt::AlignCenter);
    allDay->setFixedWidth(55);
    headers->addWidget(allDay);
    headerArea->setWidget(headerContent);
    auto *headerRow = new QHBoxLayout;
    headerRow->setSpacing(0);
    headerRow->addWidget(headerArea);
    headerRow->addSpacing(12);

    timeline = new QScrollArea;
    timeline->setObjectName("timeline");
    timeline->setFrameShape(QFrame::NoFrame);
    timeline->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    timeline->setWidgetResizable(true);
    auto *content = new QWidget;
    content->setObjectName("weekCanvas");
    content->setAttribute(Qt::WA_StyledBackground);

    auto *grid = new QHBoxLayout(content);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(0);
    ruler = new TimeRuler(*scale);
    grid->addWidget(ruler);
    for (auto *&day : days) {
        day = new DayColumn([this](const QUuid &id, QDate target, QTime time) {
            move(id, target, time);
        }, timeline, *scale, editable);
        grid->addWidget(day, 1);
        headers->addWidget(day->header(), 1);
    }
    timeline->setWidget(content);
    timeline->viewport()->installEventFilter(this);
    connect(timeline->horizontalScrollBar(), &QScrollBar::valueChanged,
            headerArea->horizontalScrollBar(), &QScrollBar::setValue);
    auto *calendarGrid = new QVBoxLayout;
    calendarGrid->setSpacing(0);
    calendarGrid->addLayout(headerRow);
    calendarGrid->addWidget(timeline, 1);
    layout->addLayout(calendarGrid, 1);

    auto *legend = new QHBoxLayout;
    legend->setSpacing(7);
    for (const auto &item : {std::pair{Weather::Snow, QString("Больше 72 ч")},
                             std::pair{Weather::Rain, QString("24–72 ч")},
                             std::pair{Weather::Fire, QString("До 24 ч")}}) {
        auto *icon = label({});
        icon->setPixmap(weatherIcon(item.first, QColor("#655e58")).pixmap(16));
        legend->addWidget(icon);
        legend->addWidget(label(item.second, "legend"));
        legend->addSpacing(10);
    }
    legend->addStretch();
    layout->addLayout(legend);

    undoShortcut = new QShortcut(QKeySequence::Undo, this);
    undoShortcut->setEnabled(false);
    connect(undoShortcut, &QShortcut::activated, this, &Calendar::undo);

    auto *timer = new QTimer(this);
    timer->setInterval(60000);
    connect(timer, &QTimer::timeout, this, &Calendar::updateWeather);
    timer->start();
    refresh();
    scrollToTime(QTime(std::max(0, QTime::currentTime().hour() - 2), 0));

    if (!editable)
        QTimer::singleShot(0, this, [this] {
            QMessageBox box(QMessageBox::Warning, "Данные недоступны", this->readOnlyReason,
                            QMessageBox::NoButton, this);
            box.setTextFormat(Qt::PlainText);
            box.addButton("Закрыть", QMessageBox::AcceptRole);
            box.exec();
        });
}

void Calendar::showWeek(QDate day)
{
    if (!day.isValid())
        return;
    const bool changed = week != mondayOf(day);
    week = mondayOf(day);
    refresh();
    if (changed) {
        const auto now = QDateTime::currentDateTime();
        const int hour = week == mondayOf(now.date()) ? std::max(0, now.time().hour() - 2) : 8;
        scrollToTime(QTime(compactWeek ? 0 : hour, 0));
    }
}

void Calendar::refresh()
{
    today = QDate::currentDate();
    const auto end = week.addDays(6);
    auto format = [](QDate date, const QString &pattern) { return russian.toString(date, pattern); };
    const QString firstFormat = week.year() != end.year() ? "d MMMM yyyy"
        : week.month() != end.month() ? "d MMMM" : "d";
    period->setText(format(week, firstFormat) + " – " + format(end, "d MMMM yyyy"));
    weekNote->setText(week == mondayOf(today) ? "Текущая неделя" : QString());

    QList<const Deadline *> ordered;
    for (const auto &task : tasks)
        ordered.append(&task);
    std::stable_sort(ordered.begin(), ordered.end(), [](const Deadline *a, const Deadline *b) {
        return a->time < b->time;
    });

    const bool hasMarkers = std::any_of(ordered.cbegin(), ordered.cend(), [this, end](const Deadline *task) {
        const auto start = task->startDate();
        return start.isValid() && start >= week && start <= end;
    });
    weekHeader->setFixedHeight(hasMarkers ? 104 : 55);
    for (size_t i = 0; i < days.size(); ++i) {
        auto *column = days[i];
        const auto date = week.addDays(i);
        column->setDay(date, today);
        column->clear();
        for (const auto *task : ordered) {
            if (task->startDate() == date)
                column->addStart(task->title);
            if (task->date == date) {
                const auto id = task->id;
                column->addCard(*task, readOnlyReason.isEmpty(),
                    [this, id] { edit(id); }, [this, id] { toggle(id); },
                    [this, id] { remove(id); });
            }
        }
        column->showStartMarkers(hasMarkers);
    }

    relayoutTimeline();
    undoShortcut->setEnabled(lastMove.has_value());
    updateWeather();
}

void Calendar::relayoutTimeline()
{
    TimelineScale::Hours rows{};
    if (compactWeek) {
        for (const auto *day : days) {
            const auto counts = day->hourCounts();
            for (size_t hour = 0; hour < rows.size(); ++hour)
                rows[hour] = std::max(rows[hour], counts[hour]);
        }
    }
    scale->configure(compactWeek, timeline->viewport()->height(), rows);
    timeline->widget()->setFixedHeight(scale->height());
    for (auto *day : days)
        day->arrange();
    ruler->update();
}

bool Calendar::eventFilter(QObject *watched, QEvent *event)
{
    if (timeline && watched == timeline->viewport() && event->type() == QEvent::Resize && compactWeek)
        QTimer::singleShot(0, this, &Calendar::relayoutTimeline);
    return QWidget::eventFilter(watched, event);
}

void Calendar::updateWeather()
{
    const auto now = QDateTime::currentDateTime();
    if (now.date() != today) {
        refresh();
        return;
    }
    for (auto *column : days)
        column->updateForecast(now);
    updateDesktopWidget(now);
}

void Calendar::scrollToTime(QTime time)
{
    QTimer::singleShot(0, this, [this, time] {
        timeline->verticalScrollBar()->setValue(scale->yForTime(time) - TimelineScale::top);
    });
}

static auto findTask(QVector<Deadline> &tasks, const QUuid &id)
{
    return std::find_if(tasks.begin(), tasks.end(), [&id](const Deadline &task) {
        return task.id == id;
    });
}

bool Calendar::apply(QVector<Deadline> next)
{
    if (!readOnlyReason.isEmpty())
        return false;
    QString error;
    if (!saveDeadlines(path, next, error)) {
        QMessageBox box(QMessageBox::Warning, "Ошибка сохранения",
                        "Изменения не сохранены.\n\n" + error, QMessageBox::NoButton, this);
        box.setTextFormat(Qt::PlainText);
        box.addButton("Закрыть", QMessageBox::AcceptRole);
        box.exec();
        refresh();
        return false;
    }
    tasks = std::move(next);
    example->hide();
    return true;
}

void Calendar::edit(const QUuid &id)
{
    if (!readOnlyReason.isEmpty())
        return;
    const auto now = QDateTime::currentDateTime();
    const bool existing = !id.isNull();
    auto next = tasks;
    auto task = findTask(next, id);
    if (existing && task == next.end())
        return;
    Deadline draft{QUuid::createUuid(), {}, week == mondayOf(now.date()) ? now.date() : week,
                   QTime(18, 0), QColor("#e18e69")};
    Editor editor(existing ? *task : draft, existing, this);
    const int choice = editor.exec();
    if (choice == QDialog::Rejected)
        return;

    const bool removed = choice == Editor::Deleted;
    const bool replacedMovedDate = existing && lastMove && lastMove->id == id
        && (removed || task->date != editor.result.date || task->time != editor.result.time);
    if (removed)
        next.erase(task);
    else if (existing)
        *task = editor.result;
    else
        next.append(editor.result);
    if (!apply(std::move(next)))
        return;
    if (replacedMovedDate)
        lastMove.reset();
    if (removed)
        refresh();
    else {
        showWeek(editor.result.date);
        scrollToTime(QTime(std::max(0, editor.result.time.hour() - 1), 0));
    }
}

void Calendar::remove(const QUuid &id)
{
    auto next = tasks;
    auto task = findTask(next, id);
    if (task == next.end() || !confirmRemoval(this))
        return;
    next.erase(task);
    if (apply(std::move(next))) {
        if (lastMove && lastMove->id == id)
            lastMove.reset();
        refresh();
    }
}

void Calendar::toggle(const QUuid &id)
{
    auto next = tasks;
    auto task = findTask(next, id);
    if (task == next.end())
        return;
    task->done = !task->done;
    if (apply(std::move(next)))
        refresh();
}

void Calendar::move(const QUuid &id, QDate date, QTime time)
{
    auto next = tasks;
    auto task = findTask(next, id);
    if (task == next.end())
        return;
    if (!time.isValid())
        time = task->time;
    if (task->date == date && task->time == time)
        return;
    if (!QDateTime(date, time).isValid()) {
        QMessageBox box(QMessageBox::Warning, "Перенос дедлайна",
            "На выбранную дату это местное время недоступно.", QMessageBox::NoButton, this);
        box.addButton("Закрыть", QMessageBox::AcceptRole);
        box.exec();
        return;
    }
    const Move change{id, task->date, task->time, date, time};
    task->date = date;
    task->time = time;
    if (apply(std::move(next))) {
        lastMove = change;
        refresh();
    }
}

void Calendar::undo()
{
    if (!lastMove)
        return;
    auto next = tasks;
    auto task = findTask(next, lastMove->id);
    if (task == next.end() || task->date != lastMove->afterDate || task->time != lastMove->afterTime)
        return;
    const auto original = *lastMove;
    task->date = original.beforeDate;
    task->time = original.beforeTime;
    if (apply(std::move(next))) {
        lastMove.reset();
        showWeek(original.beforeDate);
        scrollToTime(QTime(std::max(0, original.beforeTime.hour() - 1), 0));
    }
}

void Calendar::loadExample()
{
    const auto now = QDateTime::currentDateTime();
    QVector<Deadline> sample;
    const auto addSample = [&](QString title, QDateTime due, QColor color, int lead = 0, bool done = false) {
        sample.append({QUuid::createUuid(), std::move(title), due.date(),
                      QTime(due.time().hour(), due.time().minute()), color, lead, done});
    };
    addSample("Отправить макет", now.addSecs(4 * 3600), QColor("#e68a5c"));
    addSample("Сверить список правок", now.addSecs(36 * 3600), QColor("#7e9fd6"), 3);
    addSample("Подготовить презентацию", now.addSecs(5 * 86400), QColor("#a58bc6"), 2);
    const int daysSinceMonday = now.date().dayOfWeek() - 1;
    addSample("Согласовать план", daysSinceMonday > 0 ? now.addDays(-1) : now.addSecs(-3 * 3600),
              QColor("#e29caa"));
    addSample("Собрать материалы", now.addDays(-std::min(2, daysSinceMonday)),
              QColor("#82ac92"), 1, true);
    if (apply(std::move(sample))) {
        showWeek(now.date());
        scrollToTime(QTime(std::max(0, now.time().hour() - 1), 0));
    }
}

Calendar::~Calendar() = default;

void Calendar::closeEvent(QCloseEvent *event)
{
    if (desktopWidget && desktopWidget->isVisible()) {
        hide();
        event->ignore();
        return;
    }
    QWidget::closeEvent(event);
}

void Calendar::showDesktopWidget()
{
    if (!desktopWidget) {
        desktopWidget = std::make_unique<QDialog>(nullptr, Qt::Tool | Qt::WindowStaysOnTopHint);
        desktopWidget->setObjectName("desktopWidget");
        desktopWidget->setAttribute(Qt::WA_MacAlwaysShowToolWindow);
        desktopWidget->setWindowTitle("Подгорает · Виджет");
        desktopWidget->setMinimumWidth(338);
        auto *layout = new QVBoxLayout(desktopWidget.get());
        layout->setContentsMargins(14, 12, 14, 12);
        layout->addWidget(label("Ближайшие дедлайны", "widgetHeading"));
        desktopTasks = new DeadlineTimeline;
        layout->addWidget(desktopTasks);
        auto *open = new QPushButton("Открыть календарь");
        open->setObjectName("widgetOpenCalendar");
        layout->addWidget(open);
        connect(open, &QPushButton::clicked, this, [this] {
            showNormal();
            raise();
            activateWindow();
        });
        connect(desktopWidget.get(), &QDialog::finished, this, [this] {
            if (!isVisible())
                QApplication::quit();
        });
    }
    desktopWidget->show();
    updateDesktopWidget(QDateTime::currentDateTime());
    desktopWidget->raise();
}

void Calendar::updateDesktopWidget(const QDateTime &now)
{
    if (!desktopWidget || !desktopWidget->isVisible())
        return;

    QVector<const Deadline *> upcoming;
    int overdue = 0;
    for (const auto &task : tasks) {
        if (task.done)
            continue;
        if (forecast(task, now).weather == Weather::Late)
            ++overdue;
        else
            upcoming.append(&task);
    }
    std::stable_sort(upcoming.begin(), upcoming.end(), [](const Deadline *a, const Deadline *b) {
        return a->date == b->date ? a->time < b->time : a->date < b->date;
    });
    if (upcoming.size() > 5)
        upcoming.resize(5);
    desktopTasks->updateTasks(upcoming, now, overdue);
    desktopWidget->adjustSize();
}
