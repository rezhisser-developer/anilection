#include "animations.h"
#include "flowlayout.h"

#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QTimer>
#include <memory>
#include <QHash>
#include <QLayout>
#include <QParallelAnimationGroup>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QEventLoop>
#include <QDialog>
#include <QApplication>
#include <QCursor>
#include <QElapsedTimer>
#include <QPointer>
#include <QWidget>


namespace Anim {

// ============================================================
// Глобальный флаг
// ============================================================

static bool s_enabled = true;

bool enabled() { return s_enabled; }
void setEnabled(bool on) { s_enabled = on; }

// ============================================================
// Частота кадров
// ============================================================

static int s_frameRate = 170;

int frameRate() { return s_frameRate; }

void setFrameRate(int fps)
{
    s_frameRate = qBound(30, fps, 500);
}

int frameInterval()
{
    return qMax(1, qRound(1000.0 / s_frameRate));
}

// ============================================================
// Прозрачность виджета
// ============================================================

// ============================================================
// Прозрачность виджета
// ============================================================
//
// Свой таймер вместо QPropertyAnimation: тот тикает 60 раз в секунду
// независимо от настройки, а нам нужно совпадать с ней.

namespace {

class OpacityFade : public QObject
{
public:
    OpacityFade(QWidget *widget, qreal from, qreal to, int duration,
                QEasingCurve::Type curve, std::function<void()> onFinished)
        : QObject(widget)
        , m_widget(widget)
        , m_from(from)
        , m_to(to)
        , m_duration(qMax(1, duration))
        , m_easing(curve)
        , m_onFinished(std::move(onFinished))
    {
        m_effect = new QGraphicsOpacityEffect(widget);
        m_effect->setOpacity(from);
        widget->setGraphicsEffect(m_effect);

        widget->setProperty("opacityFade", QVariant::fromValue<QObject*>(this));

        // Без Q_OBJECT найти мувер по типу нельзя — помечаем именем
        setObjectName(QStringLiteral("animMover"));

        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(frameInterval());

        QObject::connect(&m_timer, &QTimer::timeout, this, [this]() { step(); });

        m_clock.start();
        m_timer.start();
        step();
    }

    ~OpacityFade() override
    {
        m_timer.stop();

        if (m_widget && m_effect && m_widget->graphicsEffect() == m_effect)
            m_widget->setGraphicsEffect(nullptr);
    }private:
    void step()
    {
        if (!m_widget)
            return;

        // Эффект могли снять или заменить — например, при старте нового
        // перетаскивания карточка получает свой эффект затемнения, и Qt
        // удаляет наш. Раньше в этом месте падало (обращение к удалённому
        // QGraphicsOpacityEffect).
        if (!m_effect || m_widget->graphicsEffect() != m_effect)
        {
            m_timer.stop();
            m_effect = nullptr;

            if (m_widget)
                m_widget->setProperty("opacityFade", QVariant());

            auto callback = m_onFinished;
            m_onFinished = nullptr;

            deleteLater();

            if (callback)
                callback();

            return;
        }

        const qreal t = qBound(qreal(0.0),
                               qreal(m_clock.elapsed()) / m_duration,
                               qreal(1.0));

        const qreal eased = m_easing.valueForProgress(t);
        m_effect->setOpacity(m_from + (m_to - m_from) * eased);

        if (t < 1.0)
            return;

        m_timer.stop();

        if (m_widget->graphicsEffect() == m_effect)
            m_widget->setGraphicsEffect(nullptr);

        m_effect = nullptr;

        if (m_to <= 0.01)
            m_widget->setVisible(false);

        m_widget->setProperty("opacityFade", QVariant());

        auto callback = m_onFinished;
        m_onFinished = nullptr;

        deleteLater();

        if (callback)
            callback();
    }

    QPointer<QWidget> m_widget;
    QPointer<QGraphicsOpacityEffect> m_effect;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QEasingCurve m_easing;
    qreal m_from = 1.0;
    qreal m_to = 1.0;
    int m_duration = 1;
    std::function<void()> m_onFinished;
};

} // namespace

void fadeWidget(QWidget *widget,
                qreal from,
                qreal to,
                int duration,
                std::function<void()> onFinished,
                QEasingCurve::Type curve)
{
    if (!widget)
        return;

    // Анимации выключены — сразу в конечное состояние
    if (!s_enabled)
    {
        // Снимаем возможный эффект прозрачности: иначе виджет останется
        // затемнённым навсегда (так было после перетаскивания карточек)
        if (widget->graphicsEffect())
            widget->setGraphicsEffect(nullptr);

        widget->setVisible(to > 0.01);

        if (onFinished)
            onFinished();

        return;
    }

    // Предыдущий фейд на этом виджете больше не нужен
    if (QObject *previous = widget->property("opacityFade").value<QObject*>())
    {
        widget->setProperty("opacityFade", QVariant());
        delete previous;
    }

    new OpacityFade(widget, from, to, duration, curve, std::move(onFinished));
}

// ============================================================
// Каскад
// ============================================================
void appearCascade(const QList<QWidget*> &widgets,
                   int delayPerItem,
                   int duration)
{
    if (!s_enabled)
    {
        for (QWidget *w : widgets)
        {
            if (!w) continue;
            w->setGraphicsEffect(nullptr);
            w->setVisible(true);
        }
        return;
    }

    // Шаг 1: всем ставим прозрачность 0 и делаем видимыми
    for (QWidget *w : widgets)
    {
        if (!w) continue;

        w->setGraphicsEffect(nullptr);

        QGraphicsOpacityEffect *eff = new QGraphicsOpacityEffect(w);
        eff->setOpacity(0.0);
        w->setGraphicsEffect(eff);

        w->setVisible(true);
        w->update();
    }

    // Шаг 2: каскадная анимация прозрачности
    int i = 0;

    for (QWidget *w : widgets)
    {
        if (!w) continue;

        int delay = i * delayPerItem;

        QTimer::singleShot(delay, w, [w, duration]() {
            // Плавный разгон: при OutQuart карточка почти сразу становилась
            // непрозрачной, и каскад слева направо не читался
            fadeWidget(w, 0.0, 1.0, duration, nullptr,
                       QEasingCurve::InOutQuad);
        });

        i++;
    }
}

void disappearCascade(const QList<QWidget*> &widgets,
                      std::function<void()> onAllFinished,
                      int delayPerItem,
                      int duration)
{
    if (widgets.isEmpty())
    {
        if (onAllFinished)
            onAllFinished();
        return;
    }

    // Счётчик оставшихся — колбэк вызываем, когда все закончат
    auto remaining = std::make_shared<int>(widgets.size());

    int i = 0;

    for (QWidget *w : widgets)
    {
        if (!w)
        {
            if (--(*remaining) == 0 && onAllFinished)
                onAllFinished();
            continue;
        }

        QTimer::singleShot(i * delayPerItem, w, [w, duration, remaining, onAllFinished]() {
            fadeWidget(w, 1.0, 0.0, duration, [remaining, onAllFinished]() {
                if (--(*remaining) == 0 && onAllFinished)
                    onAllFinished();
            });
        });

        i++;
    }
}
// ============================================================
// Перенос виджета в точку (с прозрачностью)
// ============================================================

namespace {

class WidgetMover : public QObject
{
public:
    WidgetMover(QWidget *widget, const QPoint &to, int duration,
                qreal fromOpacity, qreal toOpacity,
                std::function<void()> onFinished,
                QEasingCurve::Type easing = QEasingCurve::OutQuart)
        : QObject(widget)
        , m_widget(widget)
        , m_to(to)
        , m_duration(qMax(1, duration))
        , m_fromOpacity(fromOpacity)
        , m_toOpacity(toOpacity)
        , m_onFinished(std::move(onFinished))
        , m_easing(easing)
    {
        m_from = widget->pos();

        if (!qFuzzyCompare(fromOpacity + 1.0, toOpacity + 1.0))
        {
            m_effect = new QGraphicsOpacityEffect(widget);
            m_effect->setOpacity(fromOpacity);
            widget->setGraphicsEffect(m_effect);
        }

        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(frameInterval());

        QObject::connect(&m_timer, &QTimer::timeout, this, [this]() { step(); });

        m_clock.start();
        m_timer.start();
        step();
    }

private:
    void step()
    {
        if (!m_widget)
            return;

        const qreal t = qBound(qreal(0.0),
                               qreal(m_clock.elapsed()) / m_duration,
                               qreal(1.0));

        const qreal eased = m_easing.valueForProgress(t);
        const QPoint delta = m_to - m_from;

        m_widget->move(m_from + QPoint(qRound(delta.x() * eased),
                                       qRound(delta.y() * eased)));

        if (m_effect && m_widget->graphicsEffect() == m_effect)
        {
            m_effect->setOpacity(m_fromOpacity
                                 + (m_toOpacity - m_fromOpacity) * eased);
        }

        if (t < 1.0)
            return;

        m_timer.stop();

        // Снимаем эффект только если виджет закончил прозрачным.
        // Для полностью непрозрачного снятие эффекта заставляет Qt
        // перерисовать виджет и фон под ним — видно как мигание
        if (m_toOpacity < 0.999 && m_widget->graphicsEffect() == m_effect)
            m_widget->setGraphicsEffect(nullptr);

        m_effect = nullptr;

        auto callback = m_onFinished;
        m_onFinished = nullptr;

        deleteLater();

        if (callback)
            callback();
    }

    QPointer<QWidget> m_widget;
    QGraphicsOpacityEffect *m_effect = nullptr;
    QPoint m_from;
    QPoint m_to;
    int m_duration = 1;
    qreal m_fromOpacity = 1.0;
    qreal m_toOpacity = 1.0;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QEasingCurve m_easing;
    std::function<void()> m_onFinished;
};

} // namespace

void stopMoves(QWidget *widget)
{
    if (!widget)
        return;

    const QList<QObject*> movers =
        widget->findChildren<QObject*>(QStringLiteral("animMover"));

    for (QObject *mover : movers)
        delete mover;   // деструктор останавливает таймер
}

void moveWidget(QWidget *widget,
                const QPoint &to,
                int duration,
                qreal fromOpacity,
                qreal toOpacity,
                std::function<void()> onFinished)
{
    if (!widget)
        return;

    if (!s_enabled)
    {
        if (widget->graphicsEffect())
            widget->setGraphicsEffect(nullptr);

        widget->move(to);
        widget->setVisible(toOpacity > 0.01);

        if (onFinished)
            onFinished();

        return;
    }

    // Если на виджете висит фейд — он больше не нужен
    if (QObject *previous = widget->property("opacityFade").value<QObject*>())
    {
        widget->setProperty("opacityFade", QVariant());
        delete previous;
    }

    new WidgetMover(widget, to, duration, fromOpacity, toOpacity,
                    std::move(onFinished));
}

void moveWidgetEased(QWidget *widget,
                     const QPoint &to,
                     int duration,
                     qreal fromOpacity,
                     qreal toOpacity,
                     QEasingCurve::Type easing,
                     std::function<void()> onFinished)
{
    if (!widget)
        return;

    if (!s_enabled)
    {
        widget->move(to);

        if (toOpacity <= 0.01)
            widget->setVisible(false);

        if (onFinished)
            onFinished();

        return;
    }

    if (QObject *previous = widget->property("opacityFade").value<QObject*>())
    {
        widget->setProperty("opacityFade", QVariant());
        delete previous;
    }

    new WidgetMover(widget, to, duration, fromOpacity, toOpacity,
                    std::move(onFinished), easing);
}

// ============================================================
// Плавный сдвиг элементов layout'а
// ============================================================

// ============================================================
// Покадровая анимация позиций
// ============================================================
//
// QPropertyAnimation тикает раз в 16 мс (60 fps). На мониторе 165 Гц
// это заметно как подёргивание, поэтому двигаем виджеты своим таймером:
// ~6 мс между кадрами, общий шаг для всех карточек одного сдвига.

class PositionAnimator : public QObject
{
public:
    struct Item
    {
        QPointer<QWidget> widget;
        QPoint from;
        QPoint to;
        int duration = 0;
    };

    explicit PositionAnimator(QWidget *container)
        : QObject(container)
    {
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(6);
        QObject::connect(&m_timer, &QTimer::timeout, this,
                         [this]() { step(); });
    }

    void start(QList<Item> items, std::function<void()> onFinished)
    {
        stopAndSnap();

        m_items = std::move(items);
        m_onFinished = std::move(onFinished);
        m_clock.restart();
        m_timer.setInterval(frameInterval());
        m_timer.start();
        step();
    }

    bool isRunning() const { return m_timer.isActive(); }

    // Доехать до конца мгновенно и остановиться
    void stopAndSnap()
    {
        m_timer.stop();
        m_onFinished = nullptr;

        for (Item &item : m_items)
        {
            if (QWidget *w = item.widget.data())
            {
                w->move(item.to);
                w->setProperty("animating", false);
                w->setProperty("targetPos", QVariant());
            }
        }

        m_items.clear();
    }

    // Остановиться там, где карточки сейчас — чтобы следующая анимация
    // продолжила движение с текущего места, без прыжка
    void stopKeepingCurrent(QHash<QWidget*, QPoint> *positions)
    {
        m_timer.stop();
        m_onFinished = nullptr;

        for (Item &item : m_items)
        {
            if (QWidget *w = item.widget.data())
            {
                if (positions)
                    positions->insert(w, w->pos());

                w->setProperty("animating", false);
                w->setProperty("targetPos", QVariant());
            }
        }

        m_items.clear();
    }

private:
    void step()
    {
        const qint64 elapsed = m_clock.elapsed();
        bool finished = true;

        for (Item &item : m_items)
        {
            QWidget *w = item.widget.data();

            if (!w)
                continue;

            const qreal t = (item.duration > 0)
                                ? qBound(qreal(0.0),
                                         qreal(elapsed) / item.duration,
                                         qreal(1.0))
                                : qreal(1.0);

            if (t < 1.0)
                finished = false;

            const qreal eased = m_curve.valueForProgress(t);
            const QPoint delta = item.to - item.from;

            w->move(item.from + QPoint(qRound(delta.x() * eased),
                                       qRound(delta.y() * eased)));
        }

        if (!finished)
            return;

        m_timer.stop();

        for (Item &item : m_items)
        {
            if (QWidget *w = item.widget.data())
            {
                w->move(item.to);
                w->setProperty("animating", false);
                w->setProperty("targetPos", QVariant());
            }
        }

        m_items.clear();

        auto callback = m_onFinished;
        m_onFinished = nullptr;

        if (callback)
            callback();
    }

    QTimer m_timer;
    QElapsedTimer m_clock;
    QList<Item> m_items;
    QEasingCurve m_curve = QEasingCurve(QEasingCurve::OutQuart);
    std::function<void()> m_onFinished;
};

// Один аниматор на контейнер; храним указатель в свойстве контейнера
PositionAnimator *shiftAnimator(QWidget *container, bool create)
{
    QObject *stored = container->property("shiftAnimator").value<QObject*>();
    auto *animator = static_cast<PositionAnimator*>(stored);

    if (!animator && create)
    {
        animator = new PositionAnimator(container);
        container->setProperty("shiftAnimator", QVariant::fromValue<QObject*>(animator));
    }

    return animator;
}

bool layoutShiftActive(QWidget *container)
{
    if (!container)
        return false;

    PositionAnimator *animator = shiftAnimator(container, false);

    return animator && animator->isRunning();
}

void stopLayoutShift(QWidget *container)
{
    if (!container)
        return;

    if (PositionAnimator *animator = shiftAnimator(container, false))
        animator->stopAndSnap();

    if (container->layout())
        container->layout()->setEnabled(true);
}

void animateLayoutShift(QWidget *container,
                        std::function<void()> layoutChange,
                        int duration)
{
    if (!container || !container->layout() || !s_enabled)
    {
        layoutChange();
        return;
    }

    if (!container->isVisible())
    {
        layoutChange();
        return;
    }

    QWidget *topWindow = container->window();

    const QList<QWidget*> children = container->findChildren<QWidget*>(
        QString(), Qt::FindDirectChildrenOnly
        );

    // Если предыдущий сдвиг ещё идёт, layout выключен. Новый сдвиг в этот
    // момент считался бы по неактуальной раскладке. Останавливаем
    // предыдущий там, где карточки сейчас, и дальше анимируем от этих
    // позиций — движение получается непрерывным, без прыжка.
    QHash<QWidget*, QPoint> midFlightPositions;

    if (!container->layout()->isEnabled())
    {
        if (PositionAnimator *previous = shiftAnimator(container, false))
            previous->stopKeepingCurrent(&midFlightPositions);

        for (QWidget *child : children)
        {
            child->setProperty("animating", false);
            child->setProperty("targetPos", QVariant());
        }

        // Только включаем layout: пересчёт всё равно произойдёт ниже,
        // после layoutChange() — лишний activate() на большом списке
        // давал заметный рывок в момент броска
        container->layout()->setEnabled(true);
    }

    QHash<QWidget*, QPoint> oldPositions;

    for (QWidget *child : children)
    {
        if (!child->isVisible() || child->parentWidget() != container)
            continue;

        // Карточка, не успевшая доехать, продолжает с текущей позиции
        const auto midFlight = midFlightPositions.constFind(child);

        if (midFlight != midFlightPositions.constEnd())
            oldPositions.insert(child, midFlight.value());
        else
            oldPositions.insert(child, child->pos());
    }

    // Виджеты, которые реально лежат в layout — собираем один раз.
    // Раньше для каждого ребёнка пробегали весь layout (O(n²)) — на
    // категориях в 100+ карточек это и давало тормоза
    QSet<QWidget*> layoutItems;

    {
        QLayout *layout = container->layout();

        for (int i = 0; i < layout->count(); ++i)
        {
            QLayoutItem *item = layout->itemAt(i);

            if (item && item->widget())
                layoutItems.insert(item->widget());
        }
    }

    // Видимая область: анимировать карточки за пределами экрана смысла нет,
    // они всё равно не видны, а каждая анимация — это перерисовка
    QRect visibleRect;

    for (QWidget *w = container->parentWidget(); w; w = w->parentWidget())
    {
        if (auto *scroll = qobject_cast<QScrollArea*>(w))
        {
            // mapTo(parent) требует, чтобы parent был предком — здесь
            // наоборот, поэтому считаем через глобальные координаты
            const QPoint vpTopLeft = container->mapFromGlobal(
                scroll->viewport()->mapToGlobal(QPoint(0, 0)));

            visibleRect = QRect(vpTopLeft, scroll->viewport()->size());
            break;
        }
    }

    const bool limitToViewport = visibleRect.isValid();

    if (limitToViewport)
        visibleRect.adjust(-120, -120, 120, 120);

    layoutChange();
    container->layout()->activate();
    container->layout()->setEnabled(false);

    QList<PositionAnimator::Item> items;
    int animCount = 0;

    for (QWidget *child : children)
    {
        if (!child->isVisible() || child->parentWidget() != container)
            continue;

        // Точка старта для только что показанного виджета (карточка,
        // выехавшая из папки) или для только что брошенного
        const QVariant animStart = child->property("animStartPos");

        if (!oldPositions.contains(child) && !animStart.isValid()) {
            // Новая карточка: она ещё не двигалась, её позиция и так
            // финальная. targetPos не выставляем — застрявшее значение
            // потом портит отрисовку подложки папки
            child->setProperty("animating", false);
            child->setProperty("targetPos", QVariant());
            continue;
        }

        if (!layoutItems.contains(child))
            continue;

        QPoint newPos = child->pos();
        QPoint oldPos = oldPositions.value(child);
        int childDuration = duration;

        // Виджет «прилетает» из заданной точки (бросок карточки или
        // карточка, выезжающая из папки) — а не из своего старого места
        if (animStart.isValid())
        {
            oldPos = animStart.toPoint();
            child->setProperty("animStartPos", QVariant());

            // Порядок отрисовки соседей в Qt зависит от порядка детей в
            // родителе, а он меняется при каждой вставке — из-за этого
            // сосед то уезжал под карточкой, то моргал поверх неё.
            // Такую карточку всегда поднимаем наверх.
            child->raise();

            // И приезжает она чуть раньше соседей — чтобы не толкались
            childDuration = qMin(duration, 132);
        }

        if (newPos == oldPos)
        {
            child->setProperty("targetPos", QVariant()); // Очищаем
            continue;
        }

        // За пределами экрана — просто оставляем на новом месте
        if (limitToViewport)
        {
            const QRect oldRect(oldPos, child->size());
            const QRect newRect(newPos, child->size());

            if (!oldRect.intersects(visibleRect)
                && !newRect.intersects(visibleRect))
            {
                child->setProperty("animating", false);
                child->setProperty("targetPos", QVariant());
                continue;
            }
        }

        child->setProperty("targetPos", newPos); // <--- Сохраняем финальную позицию

        child->move(oldPos);
        child->setProperty("animating", true);

        PositionAnimator::Item item;
        item.widget = child;
        item.from = oldPos;
        item.to = newPos;
        item.duration = childDuration;

        items.append(item);
        animCount++;
    }

    if (animCount > 0)
    {
        shiftAnimator(container, true)->start(items, [container]() {
            container->layout()->setEnabled(true);

            // Если во время анимации у папки скрылись/появились карточки,
            // раскладку нужно пересчитать сразу — иначе на их месте
            // остаётся пустое пространство
            if (container->property("relayoutAfterAnim").toBool())
            {
                container->setProperty("relayoutAfterAnim", QVariant());
                container->layout()->activate();
            }
            else
            {
                // Карточки уже стоят ровно там, куда их положил layout —
                // полный activate() тут не нужен (на больших списках это
                // как раз давало рывок в конце анимации)
                container->layout()->invalidate();
            }

            // Обновляем только тело категории, а не всё окно
            container->update();
        });
    }
    else
    {
        container->layout()->setEnabled(true);
        container->update();
    }
}

// ============================================================
// Появление диалога «вылетом»
// ============================================================
//
// Свой таймер вместо QPropertyAnimation: тот тикает 60 раз в секунду
// независимо от настройки частоты кадров.

namespace {

class DialogPopupAnimator : public QObject
{
public:
    DialogPopupAnimator(QDialog *dialog, const QRect &from, const QRect &to,
                        int duration)
        : QObject(dialog)
        , m_dialog(dialog)
        , m_from(from)
        , m_to(to)
        , m_duration(qMax(1, duration))
    {
        m_timer.setTimerType(Qt::PreciseTimer);
        m_timer.setInterval(frameInterval());

        QObject::connect(&m_timer, &QTimer::timeout, this, [this]() { step(); });

        m_clock.start();
        m_timer.start();
        step();
    }

private:
    void step()
    {
        if (!m_dialog)
            return;

        const qreal t = qBound(qreal(0.0),
                               qreal(m_clock.elapsed()) / m_duration,
                               qreal(1.0));

        // Геометрия — OutQuint (очень плавное торможение)
        const qreal geo = m_geoEasing.valueForProgress(t);

        QRect rect;
        rect.setLeft(qRound(m_from.left()   + (m_to.left()   - m_from.left())   * geo));
        rect.setTop(qRound(m_from.top()     + (m_to.top()    - m_from.top())    * geo));
        rect.setRight(qRound(m_from.right() + (m_to.right()  - m_from.right())  * geo));
        rect.setBottom(qRound(m_from.bottom()+ (m_to.bottom() - m_from.bottom()) * geo));

        m_dialog->setGeometry(rect);

        const qreal opacity = m_opacityEasing.valueForProgress(t);
        m_dialog->setWindowOpacity(opacity);

        if (t < 1.0)
            return;

        m_timer.stop();

        m_dialog->setGeometry(m_to);
        m_dialog->setWindowOpacity(1.0);

        deleteLater();
    }

    QPointer<QDialog> m_dialog;
    QRect m_from;
    QRect m_to;
    int m_duration = 1;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QEasingCurve m_geoEasing = QEasingCurve(QEasingCurve::OutQuint);
    QEasingCurve m_opacityEasing = QEasingCurve(QEasingCurve::OutCubic);
};

} // namespace

void showDialog(QDialog *dialog, int duration)
{
    if (!dialog) return;

    if (!s_enabled) {
        dialog->exec();
        return;
    }

    // Если передали дефолтное быстрое время, принудительно ставим 300мс для плавности
    if (duration <= Dur::Normal)
        duration = 300;

    dialog->setWindowOpacity(0.0);
    dialog->show();
    QApplication::processEvents();

    QRect endRect = dialog->geometry();
    QRect startRect = endRect;

    // Начинаем с 85% размера (меньше скачок — плавнее картинка)
    startRect.setWidth(endRect.width() * 0.85);
    startRect.setHeight(endRect.height() * 0.85);

    startRect.moveCenter(QCursor::pos());

    dialog->setGeometry(startRect);

    new DialogPopupAnimator(dialog, startRect, endRect, duration);

    QEventLoop loop;
    QObject::connect(dialog, &QDialog::finished, &loop, &QEventLoop::quit);
    loop.exec();
}
} // namespace Anim
