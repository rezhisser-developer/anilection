#include "foldercardwidget.h"
#include "categorywidget.h"

#include "animecardwidget.h"
#include "flowlayout.h"
#include "theme.h"
#include "animations.h"
#include "wheeldragscroll.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDataStream>
#include <QElapsedTimer>
#include <QDrag>
#include <QFile>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QKeyEvent>
#include <QFontMetrics>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPropertyAnimation>
#include <QTimer>
#include <QFile>
#include <QFile>

#include <QVBoxLayout>
#include <QGraphicsOpacityEffect>

#include <utility>

// ============================================================
// Конструктор
// ============================================================

FolderCardWidget::FolderCardWidget(QWidget *parent)
    : QFrame(parent)
{
    setObjectName("FolderCard");
    setFixedSize(CardWidth, CardHeight);
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground, true);
    setCursor(Qt::PointingHandCursor);
    // Дропы НЕ принимаем — всё уходит в CategoryWidget
    setAcceptDrops(false);

    setStyleSheet(Theme::folderCardStyle());

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);
    layout->setSpacing(6);

    QWidget *posterWrapper = new QWidget(this);
    posterWrapper->setFixedSize(PosterWidth, PosterHeight);

    m_posterLabel = new QLabel(posterWrapper);
    m_posterLabel->setFixedSize(PosterWidth, PosterHeight);
    m_posterLabel->setAlignment(Qt::AlignCenter);
    m_posterLabel->setText("рџ“Ѓ");
    m_posterLabel->setStyleSheet(Theme::folderPosterPlaceholderStyle());

    m_countBadge = new QLabel(posterWrapper);
    m_countBadge->setAlignment(Qt::AlignCenter);
    m_countBadge->setAttribute(Qt::WA_StyledBackground, true);
    m_countBadge->setAutoFillBackground(false);
    m_countBadge->setStyleSheet(Theme::folderCountBadgeStyle());
    m_countBadge->hide();

    m_scoreBadge = new QLabel(posterWrapper);
    m_scoreBadge->setAlignment(Qt::AlignCenter);
    m_scoreBadge->setStyleSheet(Theme::scoreBadgeStyle());
    m_scoreBadge->hide();

    m_shikimoriBadge = new QLabel(posterWrapper);
    m_shikimoriBadge->setAlignment(Qt::AlignCenter);
    m_shikimoriBadge->setStyleSheet(Theme::shikimoriBadgeStyle());
    m_shikimoriBadge->hide();

    layout->addWidget(posterWrapper, 0, Qt::AlignHCenter);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setFixedHeight(40);
    m_titleLabel->setStyleSheet(Theme::folderTitleStyle());
    layout->addWidget(m_titleLabel);

    refreshAppearance();

    // Страховка от «потерянных» карточек: если анимация прервалась на
    // середине, состояние видимости приводится к состоянию папки
    m_stateTimer = new QTimer(this);
    m_stateTimer->setInterval(500);

    connect(m_stateTimer, &QTimer::timeout, this, [this]() {
        reconcileCardState();
    });

    m_stateTimer->start();
}

FolderCardWidget::~FolderCardWidget() = default;

// ============================================================
// Название
// ============================================================

void FolderCardWidget::setName(const QString &name)
{
    if (m_name == name)
        return;

    // Смена названия меняет высоту папки — сохраняем порядок карточек
    const QList<AnimeCardWidget*> orderBefore = cards();
    int folderIdxBefore = -1;

    if (parentWidget() && parentWidget()->layout())
    {
        if (auto *lay = static_cast<FlowLayout*>(parentWidget()->layout()))
            folderIdxBefore = lay->indexOfWidget(this);
    }

    m_name = name;
    refreshAppearance();

    restoreCardOrder(orderBefore, folderIdxBefore);
}

// ============================================================
// Карточки
// ============================================================

QList<AnimeCardWidget*> FolderCardWidget::cards() const
{
    QList<AnimeCardWidget*> result;

    QWidget *p = parentWidget();
    if (!p)
        return m_cards;

    FlowLayout *layout = static_cast<FlowLayout*>(p->layout());
    if (!layout)
        return m_cards;

    for (int i = 0; i < layout->count(); ++i)
    {
        QLayoutItem *it = layout->itemAt(i);
        if (!it || !it->widget())
            continue;

        AnimeCardWidget *card =
            qobject_cast<AnimeCardWidget*>(it->widget());

        if (card && m_cards.contains(card))
            result.append(card);
    }

    for (AnimeCardWidget *card : std::as_const(m_cards))
    {
        if (!result.contains(card))
            result.append(card);
    }

    return result;
}

int FolderCardWidget::cardCount() const
{
    return cards().size();
}

// Пересчитать раскладку сразу: без invalidate() activate() ничего не делает,
// и новая карточка остаётся с координатами (0,0) — накладывается на папку
void FolderCardWidget::relayoutBody()
{
    QWidget *body = parentWidget();

    if (!body || !body->layout())
        return;

    // Если идёт анимация сдвига — она доедет до устаревших целей и
    // карточки наложатся, поэтому сначала останавливаем её
    Anim::stopLayoutShift(body);

    // Изменился состав папки: незавершённая волна открытия/закрытия
    // ехала бы в старые координаты. Отменяем её и приводим карточки
    // к состоянию папки
    ++m_openGeneration;
    m_waveActive = false;
    m_seqCards.clear();
    m_seqFinal.clear();

    for (AnimeCardWidget *card : cards())
    {
        if (!card)
            continue;

        card->setGraphicsEffect(nullptr);

        if (m_open)
            card->show();
        else
            card->hide();
    }

    body->layout()->invalidate();
    body->layout()->activate();

    body->update();

    if (QWidget *category = body->parentWidget())
        category->update();

    updateBackdropGeometry();
}

void FolderCardWidget::addCard(AnimeCardWidget *card)
{
    if (!card)
        return;

    if (m_cards.contains(card))
        return;

    card->setInFolder(true);
    m_cards.append(card);

    // В раскладку кладём только у ОТКРЫТОЙ папки: у закрытой карточки
    // в раскладке не лежат, иначе при следующем открытии новая карточка
    // оказывается первой (порядок берётся из раскладки)
    if (m_open)
    {
        insertCardIntoLayout(card);
        card->setGraphicsEffect(nullptr);
        card->show();
    }
    else
    {
        card->hide();
    }

    relayoutBody();

    refreshAppearance();
    emit changed();
}

void FolderCardWidget::addCardAt(AnimeCardWidget *card, int layoutIndex)
{
    if (!card)
        return;

    if (m_cards.contains(card))
        return;

    card->setInFolder(true);
    m_cards.append(card);

    QWidget *p = parentWidget();
    if (!p)
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(p->layout());
    if (!layout)
        return;

    if (layoutIndex < 0)
        layoutIndex = 0;
    if (layoutIndex > layout->count())
        layoutIndex = layout->count();

    layout->insertWidget(layoutIndex, card);

    if (m_open)
    {
        card->setGraphicsEffect(nullptr);
        card->show();
    }
    else
    {
        card->hide();
    }

    relayoutBody();

    refreshAppearance();
    emit changed();
}

void FolderCardWidget::removeCard(AnimeCardWidget *card)
{
    if (!card)
        return;

    if (!m_cards.contains(card))
        return;

    card->setInFolder(false);

    if (QWidget *p = parentWidget())
    {
        FlowLayout *layout = static_cast<FlowLayout*>(p->layout());
        if (layout)
            layout->removeWidget(card);
    }

    m_cards.removeAll(card);

    // После удаления раскладку надо пересчитать сразу — иначе оставшиеся
    // карточки остаются на старых местах и наезжают друг на друга
    relayoutBody();

    refreshAppearance();
    emit changed();
}

// ============================================================
// Открытие / закрытие
// ============================================================

void FolderCardWidget::setOpen(bool open, bool instant)
{

    // Папка ещё доигрывает ЗАКРЫТИЕ, а её уже открывают: карточки стоят
    // вперемешку (часть вне раскладки, часть в движении) — если открывать
    // сейчас, они накладываются друг на друга. Запоминаем намерение и
    // открываем сразу после того, как закрытие доиграет
    if (open && !m_open && m_waveActive)
    {
        m_pendingOpen = true;
        return;
    }

    if (m_open == open)
        return;

    const bool wasClosing = !m_open && m_waveActive;

    m_open = open;

    // Каждое переключение — новое «поколение». Колбэки старых анимаций
    // проверяют его и не трогают карточки, если папку уже переключили
    const int generation = ++m_openGeneration;

    // Частые клики: анимация не успевает, поэтому сразу ставим
    // финальное состояние — карточки никогда не «отстают»
    // Прерванное закрытие тоже доводим мгновенно: волны не должны
    // накладываться (иначе карточки наезжают друг на друга)
    const bool fastToggle = instant
                            || wasClosing
                            || (m_openTimer.isValid()
                                && m_openTimer.elapsed() < 260);

    m_openTimer.restart();

    // Новое переключение всегда начинается «с чистого листа»:
    // замороженная область от прерванного закрытия больше не нужна
    cancelCardAnimations();

    if (wasClosing)
        resetCardsForWave();

    if (m_open)
    {
        // Открываем: карточки возвращаются в раскладку в сохранённом
        // порядке
        if (!m_cards.isEmpty())
            repositionCardsInLayout();
    }
    else
    {
        // Закрываем: запоминаем порядок, пока карточки ещё в раскладке —
        // иначе после закрытия останется старый список и порядок «съедет»
        syncOrderFromLayout();
    }

    // Порядок обхода — как в layout (слева направо, потом следующая
    // строка), а не порядок добавления: иначе каскад «прыгает» и
    // правая карточка появляется раньше левой
    const QList<AnimeCardWidget*> ordered = cards();

    QList<QWidget*> widgets;
    widgets.reserve(ordered.size());

    for (AnimeCardWidget *c : ordered)
        widgets.append(c);


    if (fastToggle || !Anim::enabled() || !isVisible())
    {
        const bool wasHiddenBeforeShow = !isVisible();

        // Мгновенное состояние: и карточки, и подложка
        stopSequence();
        applyCardVisibility(m_open);
        setBackdropVisible(m_open);

        // После прерванного закрытия карточка могла выпасть из раскладки
        // (её уже успели убрать) — возвращаем все карточки на места
        if (m_open && !m_cards.isEmpty())
            repositionCardsInLayout();

        // Раскладка считает координаты только для показанных виджетов —
        // пересчитываем уже с видимыми карточками
        if (m_open && parentWidget() && parentWidget()->layout())
        {
            parentWidget()->layout()->invalidate();
            parentWidget()->layout()->activate();
        }

        // Старт приложения: папка была открыта из сохранения ещё до
        // показа окна, поэтому анимации не было. Волну проиграем в
        // showEvent — когда окно действительно появится
        if (m_open && wasHiddenBeforeShow && !instant && Anim::enabled())
            m_pendingStartupWave = true;
    }
    else if (m_open)
    {
        // Подложка проявляется вместе с карточками
        setBackdropVisible(true);
        startOpenSequence();
    }
    else
    {
        // Подложка уходит вместе с карточками
        setBackdropVisible(false);
        startCloseSequence();
    }

    updateStyle();

    emit openStateChanged(this, m_open);
    emit changed();
}

// ============================================================
// Последовательное раскрытие / закрытие
// ============================================================
//
// Открытие: карточка появляется «из-за» предыдущей (папки или прошлой
// карточки), выезжает на своё место и по пути проявляется. Как только она
// встала — стартует следующая. Соседи сдвигаются по одной, поэтому
// пустое место нигде не появляется рывком.
// Закрытие — то же самое в обратном порядке.

// ============================================================
// Плавная подложка под карточками
// ============================================================

QList<QRect> FolderCardWidget::backdropRects() const
{
    QList<QRect> result;

    if (!m_open)
        return result;

    QWidget *body = parentWidget();

    if (!body)
        return result;

    constexpr int marginX = 7;
    constexpr int marginY = 7;

    // Во время волны область считаем по ФИНАЛЬНЫМ позициям карточек,
    // чтобы панель не пересчитывалась на каждом шаге
    const bool waveRunning = m_waveActive
                              || (m_seqTimer && m_seqTimer->isActive());

    QList<QRect> cardRects;
    cardRects.append(QRect(pos(), size()));

    for (AnimeCardWidget *card : cards())
    {
        if (!card || card->parentWidget() != body)
            continue;

        // Во время волны карточки скрыты по очереди, но область панели
        // должна быть полной и постоянной — иначе она «ползёт» лесенкой
        if (card->isHidden() && !waveRunning)
            continue;

        QPoint p = card->pos();

        if (waveRunning)
        {
            const int idx = m_seqCards.indexOf(card);

            if (idx >= 0 && idx < m_seqFinal.size())
                p = m_seqFinal.at(idx);
        }

        cardRects.append(QRect(p, card->size()));
    }

    std::sort(cardRects.begin(), cardRects.end(),
              [](const QRect &a, const QRect &b) { return a.y() < b.y(); });

    QRect row;
    int rowTop = INT_MIN;
    QList<QRect> rows;

    for (const QRect &g : std::as_const(cardRects))
    {
        if (row.isNull() || qAbs(g.y() - rowTop) < 30)
        {
            row = row.isNull() ? g : row.united(g);

            if (rowTop == INT_MIN)
                rowTop = g.y();
        }
        else
        {
            rows.append(row);
            row = g;
            rowTop = g.y();
        }
    }

    if (!row.isNull())
        rows.append(row);

    for (const QRect &r : rows)
        result.append(r.adjusted(-marginX, -marginY, marginX, marginY));

    return result;
}

void FolderCardWidget::updateBackdropGeometry()
{
    // Область считается на момент отрисовки, поэтому достаточно
    // попросить тело перерисоваться
    updateCategoryBackground();
}

void FolderCardWidget::updateCategoryBackground()
{
    QWidget *body = parentWidget();

    if (!body)
        return;

    // Достаточно тела категории: подложка рисуется именно в нём
    body->update();
}

void FolderCardWidget::setBackdropVisible(bool visible)
{
    if (!m_backdropFade)
    {
        m_backdropFade = new QTimer(this);
        m_backdropFade->setTimerType(Qt::PreciseTimer);
        m_backdropFade->setInterval(Anim::frameInterval());

        QObject::connect(m_backdropFade, &QTimer::timeout, this, [this]() {
            const qreal target = m_open ? 1.0 : 0.0;
            const qreal diff = target - m_backdropAlpha;

            if (qAbs(diff) < 0.02)
            {
                m_backdropAlpha = target;
                m_backdropFade->stop();
                updateCategoryBackground();
                return;
            }

            m_backdropAlpha += diff * 0.28;

            if (m_backdropAlpha < 0.001)
                m_backdropAlpha = 0.0;

            updateCategoryBackground();
        });
    }

    if (!Anim::enabled())
    {
        m_backdropAlpha = visible ? 1.0 : 0.0;
        updateCategoryBackground();
        return;
    }

    if (visible)
    {
        updateCategoryBackground();

        // Раскладка может быть ещё не готова (старт приложения с уже
        // открытой папкой) — просим перерисовать чуть позже
        QTimer::singleShot(120, this, [this]() {
            if (m_open)
                updateCategoryBackground();
        });
    }
    else if (!m_backdropFade->isActive())
    {
        m_backdropAlpha = 0.0;
    }

    m_backdropFade->start();
}


void FolderCardWidget::stopSequence()
{
    m_waveActive = false;

    if (m_seqTimer)
        m_seqTimer->stop();

    // Если волна прервалась (например, папку закрыли на лету),
    // раскладка не должна остаться выключенной
    if (QWidget *body = parentWidget())
    {
        if (body->layout() && !body->layout()->isEnabled())
        {
            body->layout()->setEnabled(true);
            body->layout()->invalidate();
        }
    }

    m_seqCards.clear();
    m_seqFinal.clear();
    m_seqIndex = 0;
}

void FolderCardWidget::reconcileCardState()
{
    // Пока идёт волна, видимостью управляет она
    if (m_waveActive || (m_seqTimer && m_seqTimer->isActive()))
        return;

    for (AnimeCardWidget *card : cards())
    {
        if (!card)
            continue;

        if (m_open)
        {
            if (!card->isVisible())
            {
                card->show();
            }
        }
        else if (card->isVisible())
        {
            card->hide();
            card->setGraphicsEffect(nullptr);
        }
    }
}

void FolderCardWidget::ensureSeqTimer(int interval)
{
    Q_UNUSED(interval);

    if (!m_seqTimer)
    {
        m_seqTimer = new QTimer(this);
        m_seqTimer->setTimerType(Qt::PreciseTimer);

        // Каждый тик — следующий шаг волны
        QObject::connect(m_seqTimer, &QTimer::timeout, this, [this]() {
            if (m_waveActive && m_open)
                stepOpenWave();
        });
    }
}

// ============================================================
// Раскрытие: каждая карточка — свой независимый таймер
// ============================================================
//
// Раньше шаги шли по общему индексу: один неудачный шаг останавливал всю
// волну, и карточка «пропускалась» (пустое место до конца анимации).
// Теперь у каждой карточки свой отложенный запуск, поэтому сбой одного
// шага не влияет на остальные.

void FolderCardWidget::startOpenSequence()
{
    stopSequence();

    m_waveActive = true;


    QWidget *body = parentWidget();
    FlowLayout *layout = body ? static_cast<FlowLayout*>(body->layout()) : nullptr;

    if (!layout)
    {
        applyCardVisibility(true);
        return;
    }

    const int generation = m_openGeneration;
    m_seqOpening = true;
    m_seqCards.clear();

    for (AnimeCardWidget *card : cards())
    {
        if (card)
            m_seqCards.append(QPointer<AnimeCardWidget>(card));
    }

    if (m_seqCards.isEmpty())
        return;

    // 1. Все карточки сразу ставим в раскладку. Это делается синхронно,
    //    без анимации сдвига: иначе каждый шаг волны прерывал бы
    //    предыдущий сдвиг, и соседи «дёргались»
    const int folderIdx = layout->indexOfWidget(this);

    if (folderIdx < 0)
        return;

    int at = folderIdx + 1;

    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
    {
        if (!card)
            continue;

        layout->removeWidget(card);
        layout->insertWidget(at++, card);
    }

    // Без invalidate() activate() ничего не пересчитывает — карточки
    // оставались с координатами (0,0)
    layout->invalidate();
    layout->activate();

    // 2. Раскладка считает координаты только для ПОКАЗАННЫХ виджетов,
    //    поэтому карточки приходится на миг показать. Чтобы этот миг не
    //    попал на экран (иначе видно, будто все карточки появились сразу),
    //    на время расчёта отключаем перерисовку тела
    body->setUpdatesEnabled(false);

    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
    {
        if (!card)
            continue;

        card->setGraphicsEffect(nullptr);
        card->show();
    }

    layout->invalidate();
    layout->activate();

    // 3. Фиксируем финальные позиции
    m_seqFinal.clear();

    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
        m_seqFinal.append(card ? card->pos() : QPoint());

    body->setUpdatesEnabled(true);

    // Пока идёт волна, раскладку не пересчитываем: иначе Qt вернёт
    // летящую карточку в её слот, и сдвиг будет не виден
    layout->setEnabled(false);

    // Карточки папки оставляем ПОКАЗАННЫМИ, но полностью прозрачными.
    // Для раскладки они видимы, поэтому остальные карточки категории
    // (которые вне папки) сразу встают на свои финальные места — иначе
    // они «ползли» бы вслед за появлением карточек папки. А волна
    // проявляет каждую карточку в свой шаг.
    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
    {
        if (!card)
            continue;

        card->setGraphicsEffect(nullptr);

        auto *hidden = new QGraphicsOpacityEffect(card);
        hidden->setOpacity(0.0);
        card->setGraphicsEffect(hidden);

        card->show();
    }

    updateBackdropGeometry();


    // Волна на одном таймере: шаг за шагом, строго последовательно
    ensureSeqTimer(115);
    m_seqIndex = 0;

    if (m_seqTimer)
    {
        m_seqTimer->setInterval(115);
        m_seqTimer->setSingleShot(false);
        m_seqTimer->start();
    }


    // Первый шаг — сразу, не ждём первого тика
    QTimer::singleShot(0, this, [this]() { stepOpenWave(); });
}

void FolderCardWidget::stepOpenWave()
{
    if (!m_open)
    {
        stopSequence();
        m_waveActive = false;
        return;
    }

    if (m_seqIndex >= m_seqCards.size())
    {
        if (m_seqTimer)
            m_seqTimer->stop();

        // Даём последней карточке долететь, иначе она «прыгнет» в слот
        const int generation = m_openGeneration;

        QTimer::singleShot(220, this, [this, generation]() {
            if (generation != m_openGeneration || !m_open)
                return;

            finishOpenWave();
        });
        return;
    }

    AnimeCardWidget *c = m_seqCards.at(m_seqIndex).data();
    const int i = m_seqIndex++;

    if (!c)
        return;

    QPointer<QWidget> prev = (i == 0)
                                 ? static_cast<QWidget*>(this)
                                 : static_cast<QWidget*>(m_seqCards.at(i - 1).data());

    const QPoint startPos = prev ? prev->pos() : pos();
    const QPoint finalPos = (i < m_seqFinal.size()) ? m_seqFinal.at(i) : c->pos();

    // Карточка уже показана (прозрачной) — просто переносим её в точку
    // старта, за предыдущий элемент
    c->move(startPos);

    // Появляется за предыдущей и выезжает на место, проявляясь по пути.
    // Эффект прозрачности снимается в WidgetMover только если карточка
    // осталась прозрачной — иначе лишняя перерисовка

    Anim::moveWidget(c, finalPos, 170, 0.0, 1.0);


    updateBackdropGeometry();
}

void FolderCardWidget::finishOpenWave()
{
    m_waveActive = false;


    // Возвращаем раскладке управление и выравниваем карточки по слотам
    QWidget *body = parentWidget();

    if (body && body->layout())
    {
        body->layout()->setEnabled(true);
        body->layout()->invalidate();
        body->layout()->activate();
    }

    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
    {
        if (!card)
            continue;

        // Страховка: если карточка почему-то осталась прозрачной —
        // доводим до полной непрозрачности
        if (auto *effect = qobject_cast<QGraphicsOpacityEffect*>(card->graphicsEffect()))
        {
            if (effect->opacity() < 0.999)
                card->setGraphicsEffect(nullptr);
        }

        card->show();
    }

    if (m_seqTimer)
        m_seqTimer->stop();

    updateBackdropGeometry();

    // Волна закончилась — возвращаем видимость по текущему
    // поиску/фильтру (пока шла волна, фильтр её не трогал)
    emit openWaveFinished();
}

void FolderCardWidget::startCloseSequence()
{
    stopSequence();

    m_waveActive = true;

    QWidget *body = parentWidget();
    FlowLayout *layout = body ? static_cast<FlowLayout*>(body->layout()) : nullptr;

    if (!layout)
    {
        applyCardVisibility(false);
        return;
    }

    const QList<AnimeCardWidget*> ordered = cards();

    m_seqOpening = false;
    m_seqCards.clear();
    m_seqFinal.clear();

    for (AnimeCardWidget *card : ordered)
    {
        if (!card)
            continue;

        card->setGraphicsEffect(nullptr);
        card->show();

        m_seqCards.append(QPointer<AnimeCardWidget>(card));
        m_seqFinal.append(card->pos());
    }

    if (m_seqCards.isEmpty())
    {
        finishCloseSequence();
        return;
    }

    const int generation = m_openGeneration;
    // Плавное закрытие: карточка не «выстреливает», а мягко уезжает и
    // гаснет; шаг чуть меньше длительности, поэтому карточки уходят
    // с наложением — каскад выглядит плавнее
    const int stepDelay = 165;
    const int slideDuration = 200;
    const int shiftDuration = 180;
    const int count = m_seqCards.size();

    ensureSeqTimer(0);

    if (m_seqTimer)
    {
        m_seqTimer->setInterval(stepDelay * count + slideDuration + 300);
        m_seqTimer->start();
    }

    const QPointer<FolderCardWidget> self(this);

    // Закрываем с конца: каждая карточка уезжает на предыдущую и гаснет
    for (int n = 0; n < count; ++n)
    {
        const int i = count - 1 - n;
        const QPointer<AnimeCardWidget> card = m_seqCards.at(i);
        const QPoint target = (i == 0) ? pos() : m_seqFinal.at(i - 1);

        QTimer::singleShot(n * stepDelay, this,
                           [self, generation, card, target, slideDuration, shiftDuration]() {
            if (!self || generation != self->m_openGeneration || self->m_open)
                return;

            AnimeCardWidget *c = card.data();

            if (!c)
                return;

            c->raise();

            QPointer<QWidget> bodyPtr = c->parentWidget();


            Anim::moveWidgetEased(c, target, slideDuration, 1.0, 0.0,
                                  QEasingCurve::InOutQuad, [c, bodyPtr, shiftDuration]() {
                QPointer<AnimeCardWidget> safe(c);

                if (!safe)
                    return;

                safe->hide();
                safe->setGraphicsEffect(nullptr);

                // Карточка ушла — раскладка схлопывается следом, чтобы
                // соседи съезжали по очереди
                QWidget *body = bodyPtr.data();

                if (!body || !body->layout())
                    return;

                AnimeCardWidget *dead = safe.data();

                Anim::animateLayoutShift(body, [body, dead]() {
                    body->layout()->removeWidget(dead);
                }, shiftDuration);
            });
        });
    }

    // После последней карточки — убрать их из раскладки и погасить фон
    QTimer::singleShot(count * stepDelay + slideDuration + 260, this, [self, generation]() {
        if (!self || generation != self->m_openGeneration || self->m_open)
            return;

        self->finishCloseSequence();
    });
}

void FolderCardWidget::finishCloseSequence()
{
    m_waveActive = false;


    // Область фона больше не нужна — карточки убраны,
    // и подложка должна уже быть полностью прозрачной

    // Страховка: ни одна карточка не должна остаться видимой
    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
    {
        if (!card)
            continue;

        card->setGraphicsEffect(nullptr);
        card->hide();
    }

    QWidget *body = parentWidget();
    FlowLayout *layout = body ? static_cast<FlowLayout*>(body->layout()) : nullptr;

    QList<AnimeCardWidget*> cardsToRemove;

    for (const QPointer<AnimeCardWidget> &card : std::as_const(m_seqCards))
    {
        if (card)
            cardsToRemove.append(card.data());
    }

    stopSequence();

    updateBackdropGeometry();

    if (!layout)
        return;

    // Пока закрытие доигрывало, папку просили открыть — делаем это
    // сейчас, когда карточки уже убраны и раскладка чистая
    if (m_pendingOpen)
    {
        m_pendingOpen = false;

        setOpen(true, false);
        return;
    }

    // Один общий сдвиг: соседи плавно съезжаются на освободившееся место
    Anim::animateLayoutShift(body, [body, cardsToRemove]() {
        FlowLayout *l = body ? static_cast<FlowLayout*>(body->layout()) : nullptr;

        if (!l)
            return;

        for (AnimeCardWidget *card : std::as_const(cardsToRemove))
        {
            if (card)
                l->removeWidget(card);
        }
    }, 120);
}

void FolderCardWidget::applyCardVisibility(bool visible)
{
    // Пока идёт последовательная анимация, видимостью управляет только она:
    // иначе карточки могут «выскочить» все сразу
    if (m_seqTimer && m_seqTimer->isActive())
        return;

    const QList<AnimeCardWidget*> ordered = cards();

    auto applyVisibility = [ordered, visible]() {
        for (AnimeCardWidget *card : ordered)
        {
            if (!card)
                continue;

            card->setGraphicsEffect(nullptr);
        card->setVisible(visible);
        }
    };

    QWidget *parent = parentWidget();
    QLayout *layout = parent ? parent->layout() : nullptr;

    if (!layout)
    {
        applyVisibility();
        return;
    }

    // Скрытие всегда анимируем: если раскладка в этот момент заморожена
    // другой анимацией, animateLayoutShift сам её аккуратно завершит и
    // РїСЂРѕРґРѕР»Р¶РёС‚ РґРІРёР¶РµРЅРёРµ СЃ С‚РµРєСѓС‰РёС… РїРѕР·РёС†РёР№. РОРЅР°С‡Рµ РјРµСЃС‚Рѕ РїРѕРґ РєР°СЂС‚РѕС‡РєР°РјРё
    // пропадает рывком — на глаз это моргание.
    if (!visible)
    {
        Anim::animateLayoutShift(parent, applyVisibility);
        return;
    }

    applyVisibility();

    // Скрытые карточки не должны занимать место в раскладке, иначе на их
    // месте остаётся пустота до следующего действия пользователя
    if (layout->isEnabled())
    {
        layout->invalidate();
        layout->activate();
    }
    else
    {
        // Раскладка «заморожена» идущей анимацией — попросим
        // пересчитать её сразу после её завершения
        parent->setProperty("relayoutAfterAnim", true);
    }
}

void FolderCardWidget::cancelCardAnimations()
{
    for (AnimeCardWidget *card : std::as_const(m_cards))
    {
        if (!card)
            continue;

        // Анимации прозрачности карточки живут в отдельном объекте
        // (свой таймер вместо QPropertyAnimation)
        if (QObject *fade = card->property("opacityFade").value<QObject*>())
        {
            card->setProperty("opacityFade", QVariant());
            delete fade;
        }

        const QList<QPropertyAnimation*> animations =
            card->findChildren<QPropertyAnimation*>();

        for (QPropertyAnimation *animation : std::as_const(animations))
            animation->stop();

        // «Доезд» карточки (WidgetMover) — тоже анимация: если её не
        // остановить, она продолжит двигать карточку уже после того,
        // как папку открыли заново, и карточки наезжают друг на друга
        Anim::stopMoves(card);

        card->setGraphicsEffect(nullptr);
    }
}

// Прерванное закрытие: часть карточек уже убрана из раскладки, часть
// ещё в движении. Приводим всё к чистому состоянию, чтобы волна
// открытия строилась с нуля и карточки ни на кого не наезжали
void FolderCardWidget::resetCardsForWave()
{
    stopSequence();
    cancelCardAnimations();

    QWidget *body = parentWidget();

    if (!body || !body->layout())
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(body->layout());

    if (!layout)
        return;

    for (AnimeCardWidget *card : std::as_const(m_cards))
    {
        if (!card)
            continue;

        layout->removeWidget(card);
        card->setGraphicsEffect(nullptr);

        // Карточку держим видимой: скрытые FlowLayout не раскладывает,
        // и тогда финальные позиции для волны считаются по мусору
        // (из-за этого карточки наезжали друг на друга)
        card->show();
    }

    layout->invalidate();
    layout->activate();
}

void FolderCardWidget::toggleOpen()
{
    setOpen(!m_open);
}

void FolderCardWidget::setMultiSelected(bool on)
{
    if (m_multiSel == on)
        return;

    m_multiSel = on;
    updateStyle();
}

void FolderCardWidget::setDropHighlight(bool on)
{
    if (m_highlighted == on)
        return;

    m_highlighted = on;
    updateStyle();
}

// ============================================================
// Layout-помощники
// ============================================================

void FolderCardWidget::takeAllFromLayout()
{
    QWidget *p = parentWidget();
    if (!p)
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(p->layout());
    if (!layout)
        return;

    QList<AnimeCardWidget*> ordered = cards();
    if (!ordered.isEmpty())
        m_cards = ordered;

    for (AnimeCardWidget *card : std::as_const(m_cards))
        layout->removeWidget(card);

    layout->removeWidget(this);
}

void FolderCardWidget::repositionCardsInLayout()
{
    QWidget *p = parentWidget();
    if (!p)
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(p->layout());
    if (!layout)
        return;

    // Источник истины — порядок в модели: он обновляется при добавлении
    // и синхронизируется из раскладки при закрытии. Если брать порядок
    // из раскладки, то у закрытой папки там могут остаться «хвосты»,
    // и новые карточки оказываются в начале
    QList<AnimeCardWidget*> ordered;

    for (AnimeCardWidget *card : std::as_const(m_cards))
    {
        if (card)
            ordered.append(card);
    }

    if (ordered.isEmpty())
        ordered = cards();

    for (AnimeCardWidget *card : std::as_const(ordered))
        layout->removeWidget(card);

    int folderIdx = layout->indexOfWidget(this);
    if (folderIdx < 0)
        return;

    int at = folderIdx + 1;
    for (AnimeCardWidget *card : std::as_const(ordered))
    {
        layout->insertWidget(at, card);
        at++;
    }

    // Раскладку пересчитываем сразу: иначе карточки остаются на старых
    // координатах и накладываются друг на друга
    relayoutBody();
}

void FolderCardWidget::insertCardIntoLayout(AnimeCardWidget *card)
{
    QWidget *p = parentWidget();
    if (!p)
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(p->layout());
    if (!layout)
        return;

    int folderPos = layout->indexOfWidget(this);
    if (folderPos < 0)
    {
        layout->addWidget(card);
        return;
    }

    int insertAt = folderPos + 1;

    for (int i = folderPos + 1; i < layout->count(); ++i)
    {
        QLayoutItem *it = layout->itemAt(i);
        if (!it || !it->widget())
            break;

        AnimeCardWidget *w =
            qobject_cast<AnimeCardWidget*>(it->widget());

        if (w && m_cards.contains(w))
        {
            insertAt = i + 1;
            continue;
        }
        break;
    }

    layout->insertWidget(insertAt, card);
}

void FolderCardWidget::updateStyle()
{
    if (m_multiSel)
    {
        setStyleSheet(
            QString("#FolderCard {"
                    "  background-color: %1;"
                    "  border: 2px solid %2;"
                    "  border-radius: %3px;"
                    "}")
                .arg(Theme::Color::AccentBlueSoft())
                .arg(Theme::Color::AccentBlue())
                .arg(Theme::Size::RadiusLarge));
        return;
    }

    if (m_highlighted)
    {
        setStyleSheet(Theme::folderCardDropStyle());
        return;
    }

    if (m_open)
    {
        setStyleSheet(Theme::folderCardOpenStyle());
        return;
    }

    setStyleSheet(Theme::folderCardStyle());
}

// ============================================================
// Р’РёР·СѓР°Р»
// ============================================================


// ============================================================
// Заглушка постера для пустой папки
// ============================================================
//
// У пустой папки нет карточки, с которой можно взять постер, поэтому
// рисуем аккуратную иконку папки в цветах темы.

namespace {

QPixmap makeEmptyFolderPixmap(int width, int height, qreal dpr)
{
    QPixmap pixmap(int(width * dpr), int(height * dpr));
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(dpr, dpr);

    const QRectF box(0.5, 0.5, width - 1.0, height - 1.0);

    // Фон плашки
    painter.setPen(QPen(QColor(Theme::Color::Border()), 1));
    painter.setBrush(QColor(Theme::Color::SurfaceActive()));
    painter.drawRoundedRect(box, Theme::Size::RadiusSmall,
                            Theme::Size::RadiusSmall);

    // Собственно папка
    const qreal folderWidth  = width * 0.5;
    const qreal folderHeight = height * 0.36;
    const QRectF folder((width - folderWidth) / 2.0,
                        (height - folderHeight) / 2.0,
                        folderWidth, folderHeight);

    const qreal tabWidth  = folderWidth * 0.45;
    const qreal tabHeight = folderHeight * 0.22;

    QPainterPath path;
    path.moveTo(folder.left(), folder.top() + tabHeight);
    path.lineTo(folder.left(), folder.top());
    path.lineTo(folder.left() + tabWidth, folder.top());
    path.lineTo(folder.left() + tabWidth + tabHeight, folder.top() + tabHeight);
    path.lineTo(folder.right(), folder.top() + tabHeight);
    path.lineTo(folder.right(), folder.bottom());
    path.lineTo(folder.left(), folder.bottom());
    path.closeSubpath();

    painter.setBrush(QColor(Theme::Color::AccentBlueSoft()));
    painter.setPen(QPen(QColor(Theme::Color::AccentBlue()), 1.6,
                        Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(path);

    return pixmap;
}

} // namespace

void FolderCardWidget::refreshAppearance()
{
    int count = cards().size();

    if (count > 0)
    {
        m_countBadge->setText(QString::number(count));
        m_countBadge->adjustSize();
        m_countBadge->move(
            2,
            PosterHeight - m_countBadge->height() - 2
            );
        m_countBadge->raise();
    }
    else
    {
        m_countBadge->hide();
    }

    QPixmap poster;
    double maxPersonal = 0.0;
    double maxShikimori = 0.0;

    // Берём порядок из layout, а не из m_cards.
    // Так постер папки = постер ПЕРВОЙ карточки в группе.
    const QList<AnimeCardWidget*> ordered = cards();

    for (AnimeCardWidget *c : std::as_const(ordered))
    {
        if (c->personalScore() > maxPersonal)
            maxPersonal = c->personalScore();

        if (c->shikimoriScore() > maxShikimori)
            maxShikimori = c->shikimoriScore();

        // Первая карточка с валидным постером
        if (poster.isNull())
        {
            QString path = c->posterPath();

            if (!path.isEmpty() && QFile::exists(path))
            {
                QPixmap tmp;
                if (tmp.load(path))
                    poster = tmp;
            }
        }
    }

    if (!poster.isNull())
    {
        // Как у карточки: пикселей должно быть больше в dpr раз,
        // иначе на масштабе 125% постер выглядит мыльным
        const qreal dpr = devicePixelRatioF();

        QPixmap scaled = poster.scaled(
            int(PosterWidth * dpr),
            int(PosterHeight * dpr),
            Qt::KeepAspectRatioByExpanding,
            Qt::SmoothTransformation
            );

        scaled.setDevicePixelRatio(dpr);

        m_posterLabel->setPixmap(scaled);
        m_posterLabel->setText(QString());
    }
    else
    {
        // Пустая папка: своя иконка вместо эмодзи
        m_posterLabel->setPixmap(makeEmptyFolderPixmap(
            PosterWidth, PosterHeight, devicePixelRatioF()));
        m_posterLabel->setText(QString());
    }

    m_posterLabel->update();

    if (maxPersonal > 0)
    {
        m_scoreBadge->setText(
            QString("★ %1").arg(maxPersonal, 0, 'f', 1)
            );
        m_scoreBadge->adjustSize();
        m_scoreBadge->move(
            PosterWidth - m_scoreBadge->width() - 6,
            6
            );
        m_scoreBadge->show();
    }
    else
    {
        m_scoreBadge->hide();
    }

    if (maxShikimori > 0)
    {
        m_shikimoriBadge->setText(
            QString("★ %1").arg(maxShikimori, 0, 'f', 1)
            );
        m_shikimoriBadge->adjustSize();
        m_shikimoriBadge->move(
            PosterWidth - m_shikimoriBadge->width() - 6,
            PosterHeight - m_shikimoriBadge->height() - 6
            );
        m_shikimoriBadge->show();
    }
    else
    {
        m_shikimoriBadge->hide();
    }

    QString title = m_name.isEmpty() ? "Папка" : m_name;

    // В раскрытом виде показываем название целиком (переносом строк)
    if (!m_titleExpanded && title.length() > 44)
        title = title.left(43).trimmed() + "…";

    if (!m_renaming)
        m_titleLabel->setText(title);

    applyTitleLayout();
}

// Высота папки подстраивается под название: в раскрытом виде она
// растёт на столько же, на сколько выросла подпись
void FolderCardWidget::applyTitleLayout()
{
    if (!m_titleLabel)
        return;

    const int collapsedTitleH = 40;

    if (!m_titleExpanded)
    {
        m_titleLabel->setFixedHeight(collapsedTitleH);

        if (width() != CardWidth || height() != CardHeight)
            setFixedSize(CardWidth, CardHeight);

        return;
    }

    QFontMetrics fm(m_titleLabel->font());

    const int textWidth = qMax(60, CardWidth - 12);

    QRect bounds = fm.boundingRect(
        QRect(0, 0, textWidth, 5000),
        Qt::TextWordWrap | Qt::AlignHCenter,
        m_titleLabel->text()
        );

    int titleH = qMax(collapsedTitleH, bounds.height() + 6);

    // Очень длинные названия ограничиваем, чтобы папка не разъехалась
    titleH = qMin(titleH, 260);

    m_titleLabel->setFixedHeight(titleH);

    setFixedSize(CardWidth, CardHeight - collapsedTitleH + titleH);
}

// В закрытой папке карточки убраны из раскладки, поэтому порядок
// приходится помнить в самом виджете. Обновляем его по текущей
// раскладке, пока карточки ещё в ней (например, перед закрытием)
void FolderCardWidget::syncOrderFromLayout()
{
    QWidget *body = parentWidget();

    if (!body || !body->layout())
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(body->layout());

    if (!layout)
        return;

    QList<AnimeCardWidget*> ordered;

    for (int i = 0; i < layout->count(); ++i)
    {
        QLayoutItem *item = layout->itemAt(i);
        AnimeCardWidget *card = item
                                    ? qobject_cast<AnimeCardWidget*>(item->widget())
                                    : nullptr;

        if (card && m_cards.contains(card))
            ordered.append(card);
    }

    // Чего нет в раскладке — оставляем в конце, чтобы ничего не потерять
    for (AnimeCardWidget *card : std::as_const(m_cards))
    {
        if (!ordered.contains(card))
            ordered.append(card);
    }

    if (ordered.size() == m_cards.size() && ordered != m_cards)
        m_cards = ordered;
}

// Раскладка пересчитывается при изменении размера, и карточки папки
// могут переставиться (первая карточка «уезжает»). Возвращаем тот же
// порядок, что был до изменения
void FolderCardWidget::restoreCardOrder(
    const QList<AnimeCardWidget*> &order, int folderIndexBefore)
{
    QWidget *p = parentWidget();

    if (!p || !p->layout())
        return;

    FlowLayout *layout = static_cast<FlowLayout*>(p->layout());

    if (!layout)
        return;

    // В закрытой папке карточки намеренно убраны из раскладки —
    // ничего не вставляем, иначе они вернутся в поток и «сдвинут» соседей
    if (!m_open)
        return;

    const int currentIdx = layout->indexOfWidget(this);

    if (currentIdx < 0)
        return;

    // Папку и её карточки вынимаем и вставляем обратно на прежнее место:
    // изменение высоты не должно сдвигать папку в раскладке (иначе
    // кажется, что карточки внутри переставились)
    layout->removeWidget(this);

    for (AnimeCardWidget *card : order)
        layout->removeWidget(card);

    int folderIdx = folderIndexBefore;

    if (folderIdx < 0 || folderIdx > layout->count())
        folderIdx = qMin(currentIdx, layout->count());

    layout->insertWidget(folderIdx, this);

    int at = folderIdx + 1;

    for (AnimeCardWidget *card : order)
    {
        layout->insertWidget(at, card);
        at++;
    }

    relayoutBody();
}

void FolderCardWidget::setTitleExpanded(bool expanded)
{
    if (m_titleExpanded == expanded)
        return;

    // Запоминаем порядок карточек и место папки ДО изменения размера
    const QList<AnimeCardWidget*> orderBefore = cards();
    int folderIdxBefore = -1;

    if (parentWidget() && parentWidget()->layout())
    {
        if (auto *lay = static_cast<FlowLayout*>(parentWidget()->layout()))
            folderIdxBefore = lay->indexOfWidget(this);
    }

    m_titleExpanded = expanded;

    refreshAppearance();

    restoreCardOrder(orderBefore, folderIdxBefore);

    if (parentWidget() && parentWidget()->layout())
        parentWidget()->layout()->invalidate();

    emit changed();
}

// ============================================================
// Переименование прямо на названии
// ============================================================

void FolderCardWidget::startInlineRename()
{
    if (m_renaming)
        return;

    if (!m_nameEdit)
    {
        m_nameEdit = new QLineEdit(this);
        m_nameEdit->setFrame(false);
        m_nameEdit->setAlignment(Qt::AlignHCenter);
        m_nameEdit->setStyleSheet(
            QString("QLineEdit {"
                    "  color: %1;"
                    "  background: %2;"
                    "  border: 1px solid %3;"
                    "  border-radius: %4px;"
                    "  padding: 2px 4px;"
                    "  font-size: %5px;"
                    "}")
                .arg(Theme::Color::TextPrimary())
                .arg(Theme::Color::InputBg())
                .arg(Theme::Color::Border())
                .arg(Theme::Size::RadiusMedium)
                .arg(Theme::Size::FontM));

        m_nameEdit->installEventFilter(this);
        m_nameEdit->clearFocus();
    m_nameEdit->hide();

        connect(m_nameEdit, &QLineEdit::returnPressed, this, [this]() {
            finishInlineRename(true);
        });

        connect(m_nameEdit, &QLineEdit::editingFinished, this, [this]() {
            finishInlineRename(true);
        });
    }

    m_renaming = true;

    // Поле встаёт ровно на место названия
    QRect target = m_titleLabel->geometry();

    if (target.isEmpty())
        target = QRect(5, height() - 45, width() - 10, 40);

    m_nameEdit->setGeometry(target.adjusted(-1, 2, 1, -2));
    m_nameEdit->setText(m_name);
    m_nameEdit->selectAll();

    // Подпись оставляем видимой (иначе разъедется раскладка),
    // но пустой
    m_titleLabel->setText(QString());

    m_nameEdit->show();
    m_nameEdit->setFocus(Qt::OtherFocusReason);
}

void FolderCardWidget::finishInlineRename(bool apply)
{
    if (!m_renaming || !m_nameEdit)
        return;

    m_renaming = false;

    const QString text = m_nameEdit->text().trimmed();

    m_nameEdit->hide();

    if (apply && !text.isEmpty() && text != m_name)
    {
        m_name = text;
        refreshAppearance();
        emit changed();
        return;
    }

    refreshAppearance();
}

bool FolderCardWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_nameEdit && event->type() == QEvent::KeyPress)
    {
        auto *ke = static_cast<QKeyEvent*>(event);

        if (ke->key() == Qt::Key_Escape)
        {
            finishInlineRename(false);
            return true;
        }
    }

    return QFrame::eventFilter(watched, event);
}

// ============================================================
// События мыши и меню
// ============================================================

void FolderCardWidget::showEvent(QShowEvent *event)
{
    QFrame::showEvent(event);

    // Волна при старте приложения не нужна — папка уже раскрыта
    m_pendingStartupWave = false;


}

void FolderCardWidget::mousePressEvent(QMouseEvent *event)
{
    // Alt + ЛКМ — только выделение рамкой
    if (event->button() == Qt::LeftButton
        && (event->modifiers() & Qt::AltModifier))
    {
        QWidget *body = parentWidget();

        if (auto *cat = qobject_cast<CategoryWidget*>(
                body ? body->parentWidget() : nullptr))
        {
            cat->beginBandSelectFromGlobal(mapToGlobal(event->pos()));
            event->accept();
            return;
        }
    }

    // Папка выделена — тащим всю пачку
    if (event->button() == Qt::LeftButton && isMultiSelected()
        && !(event->modifiers() & Qt::AltModifier))
    {
        QWidget *body = parentWidget();

        if (auto *cat = qobject_cast<CategoryWidget*>(
                body ? body->parentWidget() : nullptr))
        {
            cat->armMultiDragFrom(mapToGlobal(event->pos()));
            event->accept();
            return;
        }
    }

    if (event->button() == Qt::LeftButton)
    {
        m_dragStartPos = event->pos();
        m_pressPos     = event->pos();
        m_clickActive  = true;
    }
    QFrame::mousePressEvent(event);
}

void FolderCardWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        if (m_clickActive && (event->pos() - m_pressPos).manhattanLength() < QApplication::startDragDistance())
        {
            toggleOpen();
        }
        m_clickActive = false;
    }
    QFrame::mouseReleaseEvent(event);
}

void FolderCardWidget::mouseMoveEvent(QMouseEvent *event)
{
    // Выделенную папку тащит категория вместе с пачкой
    if (isMultiSelected())
        return;

    if (!(event->buttons() & Qt::LeftButton))
        return;

    if ((event->pos() - m_dragStartPos).manhattanLength()
        < QApplication::startDragDistance())
        return;

    // Папку утаскивают — карточки убираем сразу, без каскада:
    // иначе они висят на месте, пока папка уже едет, и там остаётся пустота
    if (m_open)
        setOpen(false, true);

    QDrag *drag = new QDrag(this);
    QMimeData *mime = new QMimeData();

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QString("folder");
    stream << reinterpret_cast<quintptr>(this);
    mime->setData("application/x-animitem", data);

    drag->setMimeData(mime);

    // 1. Без уменьшения
    drag->setPixmap(grab());
    drag->setHotSpot(event->pos());

    // 2. Мгновенное затемнение
    QGraphicsOpacityEffect *effect = new QGraphicsOpacityEffect(this);
    effect->setOpacity(0.4);
    setGraphicsEffect(effect);

    // Пока идёт drag, обычные события колеса не доходят —
    // включаем прокрутку списка через хук
    WheelDragScroll::begin();

    drag->exec(Qt::MoveAction);

    WheelDragScroll::end();

    // Возвращаем яркость плавно — иначе папка «моргает» в момент броска
    Anim::fadeWidget(this, 0.4, 1.0, Anim::Dur::Fast);
}

void FolderCardWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);

    QAction *openAction   = menu.addAction(
        m_open ? "Закрыть" : "Открыть"
        );
    QAction *renameAction = menu.addAction("Переименовать");

    QAction *expandAction = menu.addAction("Раскрыть название");
    expandAction->setCheckable(true);
    expandAction->setChecked(m_titleExpanded);

    menu.addSeparator();

    QAction *deleteAction = menu.addAction("Удалить папку");

    QAction *chosen = menu.exec(event->globalPos());

    if (chosen == openAction)
        toggleOpen();
    else if (chosen == renameAction)
        startInlineRename();
    else if (chosen == expandAction)
        setTitleExpanded(expandAction->isChecked());
    else if (chosen == deleteAction)
        emit deleteRequested();
}

// ============================================================
// Наведение мыши
// ============================================================

void FolderCardWidget::enterEvent(QEnterEvent *event)
{
    Q_UNUSED(event);

    if (!m_cards.isEmpty())
        m_countBadge->show();
}

void FolderCardWidget::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);

    m_countBadge->hide();
}

