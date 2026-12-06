#include "statsspinner.h"
#include "theme.h"

#include <QPainter>
#include <QPainterPath>

StatsSpinner::StatsSpinner(QWidget *parent)
    : QWidget(parent)
{
    // Не перехватываем клики: кнопка под кольцом должна оставаться живой
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);

    m_timer.setInterval(16);   // ~60 кадров в секунду

    connect(&m_timer, &QTimer::timeout, this, [this]() {
        m_angle = (m_angle + 6) % 360;
        update();
    });
}

void StatsSpinner::start()
{
    if (m_timer.isActive())
        return;

    m_angle = 0;
    m_timer.start();
    show();
    raise();
    update();
}

void StatsSpinner::stop()
{
    m_timer.stop();
    hide();
}

void StatsSpinner::paintEvent(QPaintEvent *)
{
    if (!m_timer.isActive() || !isVisible())
        return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Кольцо чуть меньше виджета, чтобы не обрезалось
    const int margin = 2;
    const QRectF ring = QRectF(rect()).adjusted(margin, margin, -margin, -margin);

    // Светлая дорожка — фон кольца
    QPen track(Theme::Color::Border());
    track.setWidthF(2.0);
    track.setCapStyle(Qt::RoundCap);
    painter.setPen(track);
    painter.drawArc(ring, 0, 360 * 16);

    // Акцентная дуга, вращается
    QPen arc(Theme::Color::AccentBlue());
    arc.setWidthF(2.5);
    arc.setCapStyle(Qt::RoundCap);
    painter.setPen(arc);
    painter.drawArc(ring, -m_angle * 16, 100 * 16);
}
