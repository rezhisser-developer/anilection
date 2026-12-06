#include "animecardwidget.h"
#include "categorywidget.h"
#include "animations.h"
#include "wheeldragscroll.h"

#include <QApplication>
#include <QDataStream>
#include <QDrag>
#include <QFontMetrics>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QVBoxLayout>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QTimer>
#include <QGraphicsOpacityEffect>

#include "theme.h"

AnimeCardWidget::AnimeCardWidget(QWidget *parent)
    : QFrame(parent)
{
    setObjectName("AnimeCard");
    setFixedWidth(CardWidth);
    setFixedHeight(CardHeight);
    setFrameShape(QFrame::NoFrame);
    setAttribute(Qt::WA_StyledBackground, true);
    // Дропы НЕ принимаем — всё уходит в CategoryWidget
    setAcceptDrops(false);

    applyBaseStyle();

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 5, 5, 5);
    layout->setSpacing(6);

    QWidget *posterWrapper = new QWidget(this);
    posterWrapper->setFixedSize(PosterWidth, PosterHeight);

    posterLabel = new QLabel(posterWrapper);
    posterLabel->setFixedSize(PosterWidth, PosterHeight);
    posterLabel->setAlignment(Qt::AlignCenter);
    posterLabel->setText("нет\nпостера");
    posterLabel->setStyleSheet(Theme::cardPosterPlaceholderStyle());

    scoreBadge = new QLabel(posterWrapper);
    scoreBadge->setAlignment(Qt::AlignCenter);
    scoreBadge->setStyleSheet(Theme::scoreBadgeStyle());
    scoreBadge->hide();

    shikimoriBadge = new QLabel(posterWrapper);
    shikimoriBadge->setAlignment(Qt::AlignCenter);
    shikimoriBadge->setStyleSheet(Theme::shikimoriBadgeStyle());
    shikimoriBadge->hide();

    layout->addWidget(posterWrapper, 0, Qt::AlignHCenter);

    titleLabel = new QLabel(this);
    titleLabel->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    titleLabel->setWordWrap(true);
    titleLabel->setFixedHeight(40);
    titleLabel->setStyleSheet(Theme::cardTitleStyle());

    layout->addWidget(titleLabel);

    // Клики считаем с задержкой: одиночный — раскрыть название,
    // двойной — открыть большую карточку (без случайных срабатываний
    // при перетаскивании)
    m_clickTimer = new QTimer(this);
    m_clickTimer->setSingleShot(true);
    // Задержка нужна только чтобы отличить одиночный клик от двойного;
    // 300 мс ощущались как «тормоз», 170 — почти мгновенно
    m_clickTimer->setInterval(qMin(170, QApplication::doubleClickInterval()));

    connect(m_clickTimer, &QTimer::timeout, this, [this]() {
        if (m_clickCount == 1)
        {
            toggleExpanded();

            // Запоминаем время одиночного клика: если второй придёт
            // не спеша (до 700 мс), это всё равно двойной — открываем
            m_lastSingleClick.start();
        }

        m_clickCount = 0;
    });
}

void AnimeCardWidget::setData(int shikimoriId,
                              const QPixmap &poster,
                              const QString &name,
                              const QString &russianName,
                              int episodes,
                              int airedEpisodes,
                              double shikimoriScore,
                              double personalScore,
                              const QString &posterPath)
{
    m_shikimoriId    = shikimoriId;
    m_originalName   = name;
    m_russianName    = russianName;
    m_episodes       = episodes;
    m_airedEpisodes  = airedEpisodes;
    m_shikimoriScore = shikimoriScore;
    m_personalScore  = personalScore;
    m_posterPath     = posterPath;

    if (!poster.isNull())
    {
        qreal dpr = devicePixelRatioF();

        QPixmap scaled = poster.scaled(
            int(PosterWidth * dpr),
            int(PosterHeight * dpr),
            Qt::KeepAspectRatioByExpanding,
            Qt::SmoothTransformation
            );

        scaled.setDevicePixelRatio(dpr);

        posterLabel->setPixmap(scaled);
        posterLabel->setText(QString());
    }

    updateTitle();
    updateScoreBadge();
    updateShikimoriBadge();
}

void AnimeCardWidget::setAiredEpisodes(int n)
{
    m_airedEpisodes = n;
    updateTitle();
}

void AnimeCardWidget::setPersonalScore(double s)
{
    m_personalScore = s;
    updateScoreBadge();
}

void AnimeCardWidget::setShikimoriScore(double s)
{
    m_shikimoriScore = s;
    updateShikimoriBadge();
}

void AnimeCardWidget::setWatchedDate(const QString &date)
{
    m_watchedDate = date;
}

void AnimeCardWidget::setPoster(const QPixmap &pixmap, const QString &path)
{
    if (!path.isEmpty())
        m_posterPath = path;

    if (posterLabel && !pixmap.isNull())
    {
        posterLabel->setPixmap(pixmap.scaled(
            PosterWidth, PosterHeight,
            Qt::KeepAspectRatioByExpanding,
            Qt::SmoothTransformation));
    }

    update();
}

void AnimeCardWidget::setInFolder(bool inFolder)
{
    if (m_inFolder == inFolder)
        return;

    m_inFolder = inFolder;
    m_dropHighlight = false;
    applyBaseStyle();
}

void AnimeCardWidget::setMultiSelected(bool on)
{
    if (m_multiSelected == on)
        return;

    m_multiSelected = on;

    if (on)
    {
        setStyleSheet(
            QString(
                "#AnimeCard {"
                "    background-color: %1;"
                "    border: 2px solid %2;"
                "    border-radius: %3px;"
                "}"
                )
                .arg(Theme::Color::AccentBlueSoft())
                .arg(Theme::Color::AccentBlue())
                .arg(Theme::Size::RadiusLarge)
            );
    }
    else if (!m_dropHighlight)
    {
        applyBaseStyle();
    }
}

void AnimeCardWidget::setSearchMatch(bool on)
{
    if (m_searchMatch == on)
        return;

    m_searchMatch = on;

    if (on)
    {
        // Более «жирная» синяя рамка — видно, какая именно карточка
        // подошла поиску внутри открытой папки
        setStyleSheet(
            QString(
                "#AnimeCard {"
                "    background-color: %1;"
                "    border: 3px solid %2;"
                "    border-radius: %3px;"
                "}"
                )
                .arg(Theme::Color::AccentBlueSoft())
                .arg(Theme::Color::AccentBlue())
                .arg(Theme::Size::RadiusLarge)
            );
    }
    else if (!m_multiSelected && !m_dropHighlight)
    {
        applyBaseStyle();
    }
}

void AnimeCardWidget::setFolderDropHighlight(bool on)
{
    if (m_dropHighlight == on)
        return;

    m_dropHighlight = on;

    if (on)
    {
        setStyleSheet(
            QString(
                "#AnimeCard {"
                "    background-color: %1;"
                "    border: 2px solid %2;"
                "    border-radius: %3px;"
                "}"
                )
                .arg(Theme::Color::AccentBlueSoft())
                .arg(Theme::Color::AccentBlueBorder())
                .arg(Theme::Size::RadiusLarge)
            );
    }
    else
    {
        applyBaseStyle();
    }
}

void AnimeCardWidget::applyBaseStyle()
{
    if (m_inFolder)
        setStyleSheet(Theme::cardInsideFolderStyle());
    else
        setStyleSheet(Theme::cardStyle());
}

void AnimeCardWidget::updateTitle()
{
    QString title = m_russianName.isEmpty()
    ? m_originalName
    : m_russianName;

    if (!m_expanded)
    {
        const int maxChars = 44;

        if (title.length() > maxChars)
            title = title.left(maxChars - 1).trimmed() + "…";

        titleLabel->setToolTip(
            m_russianName.isEmpty() ? m_originalName : m_russianName
            );
    }
    else
    {
        titleLabel->setToolTip(QString());
    }

    titleLabel->setText(title);
}

void AnimeCardWidget::updateScoreBadge()
{
    if (m_personalScore > 0)
    {
        scoreBadge->setText(
            QString("★ %1").arg(m_personalScore, 0, 'f', 1)
            );
        scoreBadge->adjustSize();
        scoreBadge->move(PosterWidth - scoreBadge->width() - 6, 6);
        scoreBadge->show();
    }
    else
    {
        scoreBadge->hide();
    }
}

void AnimeCardWidget::updateShikimoriBadge()
{
    if (m_shikimoriScore > 0)
    {
        shikimoriBadge->setText(
            QString("★ %1").arg(m_shikimoriScore, 0, 'f', 1)
            );
        shikimoriBadge->adjustSize();
        shikimoriBadge->move(
            PosterWidth - shikimoriBadge->width() - 6,
            PosterHeight - shikimoriBadge->height() - 6
            );
        shikimoriBadge->show();
    }
    else
    {
        shikimoriBadge->hide();
    }
}

void AnimeCardWidget::toggleExpanded()
{
    m_expanded = !m_expanded;

    const int collapsedTitleH   = 40;
    const int maxExpandedTitleH = 400;

    updateTitle();

    if (m_expanded)
    {
        QFontMetrics fm(titleLabel->font());

        int textWidth = CardWidth - 10 - 4;
        if (textWidth < 50)
            textWidth = PosterWidth - 4;

        QRect bounds = fm.boundingRect(
            QRect(0, 0, textWidth, 5000),
            Qt::TextWordWrap | Qt::AlignHCenter,
            titleLabel->text()
            );

        int titleH = bounds.height() + 8;

        if (titleH <= collapsedTitleH + 12)
        {
            titleLabel->setFixedHeight(collapsedTitleH);
            setFixedHeight(CardHeight);
            m_expanded = false;

            updateTitle();
            updateGeometry();

            if (parentWidget() && parentWidget()->layout())
                parentWidget()->layout()->invalidate();

            return;
        }

        if (titleH < collapsedTitleH)
            titleH = collapsedTitleH;
        if (titleH > maxExpandedTitleH)
            titleH = maxExpandedTitleH;

        titleLabel->setFixedHeight(titleH);
        setFixedHeight(CardHeight - collapsedTitleH + titleH);
    }
    else
    {
        titleLabel->setFixedHeight(collapsedTitleH);
        setFixedHeight(CardHeight);
    }

    updateGeometry();

    if (parentWidget() && parentWidget()->layout())
    {
        parentWidget()->layout()->invalidate();
        parentWidget()->layout()->activate();
    }

    // Перерисовываем и тело, и категорию: подложку открытой папки
    // рисует категория, и без этого под раскрытой карточкой
    // остаётся полоса без фона
    if (QWidget *body = parentWidget())
    {
        body->update();

        if (QWidget *category = body->parentWidget())
            category->update();
    }
}

void AnimeCardWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);

    QAction *editAction = menu.addAction("Редактировать");
    QAction *deleteAction = menu.addAction("Удалить");

    QAction *chosen = menu.exec(event->globalPos());

    if (chosen == editAction)
        emit editRequested();
    else if (chosen == deleteAction)
        emit deleteRequested();
}

void AnimeCardWidget::mousePressEvent(QMouseEvent *event)
{
    // Alt + ЛКМ — только выделение рамкой, без захвата карточки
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

    // Карточка выделена — тащим всю пачку, а не одну карточку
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
    }

    QFrame::mousePressEvent(event);
}

void AnimeCardWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        if (!m_dragStarted
            && (event->pos() - m_pressPos).manhattanLength()
                   < QApplication::startDragDistance())
        {
            ++m_clickCount;

            if (m_clickCount >= 2)
            {
                m_clickTimer->stop();
                m_clickCount = 0;
                m_lastSingleClick.invalidate();

                emit showDetailsRequested();
            }
            else if (m_lastSingleClick.isValid()
                     && m_lastSingleClick.elapsed() < 700)
            {
                // Неспешный второй клик — тоже двойной.
                // Перетаскивание сюда не попадает: оно не даёт клика
                m_clickTimer->stop();
                m_clickCount = 0;
                m_lastSingleClick.invalidate();

                emit showDetailsRequested();
            }
            else
            {
                // Ждём: будет ли второй клик (для одиночного — раскрытие)
                m_clickTimer->start();
            }
        }
    }

    QFrame::mouseReleaseEvent(event);
}

void AnimeCardWidget::mouseMoveEvent(QMouseEvent *event)
{
    // Выделенную карточку тащит категория целой пачкой — одиночный
    // захват здесь начинать нельзя
    if (isMultiSelected())
        return;

    if (!(event->buttons() & Qt::LeftButton))
        return;

    if ((event->pos() - m_dragStartPos).manhattanLength()
        < QApplication::startDragDistance())
        return;

    QDrag *drag = new QDrag(this);
    QMimeData *mime = new QMimeData();

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << QString("card");
    stream << reinterpret_cast<quintptr>(this);
    mime->setData("application/x-animitem", data);

    drag->setMimeData(mime);

    // 1. Без уменьшения, как и просил
    drag->setPixmap(grab());
    drag->setHotSpot(event->pos());

    m_dragStarted = true;

    // 2. Мгновенное затемнение (без анимации, чтобы не прерывалась)
    QGraphicsOpacityEffect *effect = new QGraphicsOpacityEffect(this);
    effect->setOpacity(0.4);
    setGraphicsEffect(effect);

    // Пока идёт drag, обычные события колеса не доходят —
    // включаем прокрутку списка через хук
    WheelDragScroll::begin();

    drag->exec(Qt::MoveAction);

    WheelDragScroll::end();

    // Возвращаем яркость плавно — иначе карточка «моргает» в момент броска
    Anim::fadeWidget(this, 0.4, 1.0, Anim::Dur::Fast);

    m_dragStarted = false;
}