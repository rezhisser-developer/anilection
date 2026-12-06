#pragma once

#include <QWidget>
#include <QTimer>

// Кольцо загрузки вокруг кнопки обновления статистики:
// рисует вращающуюся дугу, пока идёт запрос к Shikimori
class StatsSpinner : public QWidget
{
    Q_OBJECT

public:
    explicit StatsSpinner(QWidget *parent = nullptr);

    void start();
    void stop();
    bool isRunning() const { return m_timer.isActive(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QTimer m_timer;
    int    m_angle = 0;
};
