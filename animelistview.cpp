#include "animelistview.h"

#include "categorywidget.h"
#include "theme.h"
#include "animations.h"

#include <QKeyEvent>
#include <QScrollBar>
#include <QApplication>
#include <QPushButton>
#include <QScrollArea>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <utility>
// ============================================================
// Конструктор
// ============================================================

AnimeListView::AnimeListView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("AnimeListView");
    setAttribute(Qt::WA_StyledBackground, true);

    setStyleSheet(
        QString("#AnimeListView { background-color: %1; }")
            .arg(Theme::Color::Background())
        );
    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    // ---------- Скроллируемая область ----------
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        );

    m_content = new QWidget();
    m_content->setStyleSheet("background: transparent;");

    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(0, 0, 0, 0);
    m_contentLayout->setSpacing(14);
    m_contentLayout->addStretch();

    m_scroll->setWidget(m_content);
    outer->addWidget(m_scroll);

    // ---------- Кнопка "+ Добавить категорию" ----------
    QPushButton *addCatButton =
        new QPushButton("+  Добавить категорию", this);
    addCatButton->setFocusPolicy(Qt::NoFocus);

    m_addCategoryButton = addCatButton;

    addCatButton->setFixedHeight(40);
    addCatButton->setCursor(Qt::PointingHandCursor);
    addCatButton->setFocusPolicy(Qt::NoFocus);
    addCatButton->setStyleSheet(Theme::withHoverProperty(Theme::addCategoryButtonStyle()));

    connect(addCatButton, &QPushButton::clicked,
            this, &AnimeListView::onAddCategoryClicked);

    // ---------- Кнопка «Редактировать категории» ----------
    m_editCategoriesButton = new QPushButton("Редактировать категории", this);
    m_editCategoriesButton->setFocusPolicy(Qt::NoFocus);
    m_editCategoriesButton->setCheckable(true);
    m_editCategoriesButton->setFixedHeight(40);
    m_editCategoriesButton->setCursor(Qt::PointingHandCursor);
    m_editCategoriesButton->setFocusPolicy(Qt::NoFocus);
    m_editCategoriesButton->setStyleSheet(Theme::withHoverProperty(Theme::addCategoryButtonStyle()));
    m_editCategoriesButton->setToolTip(
        QStringLiteral("Правка названий и перетаскивание категорий"));

    // Отступы по бокам текста, чтобы он не прилипал к краям плашки
    m_editCategoriesButton->setMinimumWidth(
        m_editCategoriesButton->fontMetrics()
            .horizontalAdvance(m_editCategoriesButton->text()) + 48);

    connect(m_editCategoriesButton, &QPushButton::toggled,
            this, &AnimeListView::setEditMode);

    // ---------- Кнопка «Скрыть карточки» ----------
    m_hideCardsButton = new QPushButton("Скрыть карточки", this);
    m_hideCardsButton->setFocusPolicy(Qt::NoFocus);
    m_hideCardsButton->setCheckable(true);
    m_hideCardsButton->setFixedHeight(40);
    m_hideCardsButton->setCursor(Qt::PointingHandCursor);
    m_hideCardsButton->setFocusPolicy(Qt::NoFocus);
    m_hideCardsButton->setStyleSheet(Theme::withHoverProperty(Theme::addCategoryButtonStyle()));
    m_hideCardsButton->setToolTip(
        QStringLiteral("Свернуть карточки — удобнее менять порядок категорий"));
    m_hideCardsButton->setMinimumWidth(
        m_hideCardsButton->fontMetrics()
            .horizontalAdvance(m_hideCardsButton->text()) + 48);

    connect(m_hideCardsButton, &QPushButton::toggled,
            this, &AnimeListView::setCardsCollapsed);

    // Ряд с кнопкой «Скрыть карточки» — над основными кнопками.
    // Виден только в режиме редактирования категорий
    m_hideCardsRow = new QWidget(this);
    QHBoxLayout *hideRowLayout = new QHBoxLayout(m_hideCardsRow);
    hideRowLayout->setContentsMargins(0, 0, 0, 0);
    hideRowLayout->setSpacing(0);
    hideRowLayout->addStretch();
    hideRowLayout->addWidget(m_hideCardsButton, 0);

    m_hideCardsRow->hide();

    outer->addWidget(m_hideCardsRow);

    m_chrome = new QWidget(this);
    QHBoxLayout *chromeLayout = new QHBoxLayout(m_chrome);
    chromeLayout->setContentsMargins(0, 0, 0, 0);
    chromeLayout->setSpacing(8);
    chromeLayout->addWidget(addCatButton, 1);
    chromeLayout->addWidget(m_editCategoriesButton, 0);

    outer->addWidget(m_chrome);

    // Автопрокрутка при перетаскивании категории к краю списка
    m_dragScrollTimer = new QTimer(this);
    m_dragScrollTimer->setInterval(30);

    connect(m_dragScrollTimer, &QTimer::timeout, this, [this]() {
        if (!m_scroll || m_dragScrollDelta == 0)
        {
            m_dragScrollTimer->stop();
            return;
        }

        QScrollBar *bar = m_scroll->verticalScrollBar();
        const int value  = bar->value();
        const int target = qBound(bar->minimum(),
                                  value + m_dragScrollDelta,
                                  bar->maximum());

        if (target != value)
            bar->setValue(target);
    });
}

// ============================================================
// Сворачивание панели кнопок
// ============================================================

void AnimeListView::setChromeVisible(bool visible)
{
    if (m_chrome)
        m_chrome->setVisible(visible);
    else if (m_addCategoryButton)
        m_addCategoryButton->setVisible(visible);

    // Ряд «Скрыть карточки» показываем только в редактировании
    if (m_hideCardsRow)
        m_hideCardsRow->setVisible(visible && m_editMode);
}

// ============================================================
// Режим редактирования категорий
// ============================================================

void AnimeListView::setEditMode(bool on)
{
    m_editMode = on;

    if (m_editCategoriesButton && m_editCategoriesButton->isChecked() != on)
        m_editCategoriesButton->setChecked(on);

    if (m_hideCardsRow)
        m_hideCardsRow->setVisible(on);

    if (m_hideCardsButton && !on && m_hideCardsButton->isChecked())
        m_hideCardsButton->setChecked(false);

    if (!on)
        setCardsCollapsed(false);

    for (CategoryWidget *cat : std::as_const(m_categories))
        cat->setEditMode(on);

    // Esc выходит из режима редактирования
    if (on)
        qApp->installEventFilter(this);
    else
        qApp->removeEventFilter(this);
}

void AnimeListView::setCardsCollapsed(bool on)
{
    m_cardsCollapsed = on;

    // Во время перестановки категории идёт анимация сдвига, и раскладка
    // на это время выключена. Если её не остановить, категории не
    // пересчитают высоту и на месте карточек останется пустота
    Anim::stopLayoutShift(m_content);

    for (CategoryWidget *cat : std::as_const(m_categories))
        cat->setBodyCollapsed(on);

    if (m_contentLayout)
    {
        m_contentLayout->invalidate();
        m_contentLayout->activate();
    }
}

// Esc — выход из режима редактирования
bool AnimeListView::eventFilter(QObject *watched, QEvent *event)
{
    Q_UNUSED(watched);

    if (event->type() == QEvent::KeyPress && m_editMode)
    {
        auto *ke = static_cast<QKeyEvent*>(event);

        if (ke->key() == Qt::Key_Escape)
        {
            // Если сейчас правится название — Esc отменяет правку,
            // а не выходит из режима
            for (CategoryWidget *cat : std::as_const(m_categories))
            {
                if (cat && cat->isRenaming())
                    return false;
            }

            setEditMode(false);
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}

void AnimeListView::moveCategory(int from, int to)
{
    if (from < 0 || from >= m_categories.size())
        return;

    to = qBound(0, to, m_categories.size() - 1);

    if (from == to)
        return;

    CategoryWidget *cat = m_categories.takeAt(from);

    if (!cat)
        return;

    m_categories.insert(to, cat);

    // Плавная перестановка: анимацию двигает наш собственный таймер,
    // поэтому она учитывает частоту кадров из настроек («Производительность»)
    Anim::animateLayoutShift(m_content, [this, cat, to]() {
        m_contentLayout->removeWidget(cat);
        m_contentLayout->insertWidget(to, cat);
        cat->show();
    }, 180);

    // Во время перетаскивания сохраняем один раз, в конце
    if (!m_reordering)
        emit changed();
}

void AnimeListView::updateDragAutoScroll(QPoint globalPos)
{
    if (!m_scroll || !m_dragScrollTimer)
        return;

    QWidget *viewport = m_scroll->viewport();
    const QRect viewportRect(viewport->mapToGlobal(QPoint(0, 0)),
                             viewport->size());

    const int margin = 60;
    int delta = 0;

    if (globalPos.y() < viewportRect.top() + margin)
        delta = -26;
    else if (globalPos.y() > viewportRect.bottom() - margin)
        delta = 26;

    m_dragScrollDelta = delta;

    if (delta == 0)
        m_dragScrollTimer->stop();
    else if (!m_dragScrollTimer->isActive())
        m_dragScrollTimer->start();
}

void AnimeListView::onCategoryDragStarted(CategoryWidget *cat)
{
    if (!cat)
        return;

    m_draggedCategory = cat;
    m_reordering = true;
    m_reorderClock.invalidate();
    cat->raise();
}

void AnimeListView::onCategoryDragMoved(CategoryWidget *cat, QPoint globalPos)
{
    if (!cat || m_draggedCategory != cat)
        return;

    updateDragAutoScroll(globalPos);

    const QPoint posInContent = m_content->mapFromGlobal(globalPos);

    // Достаточно навести курсор на любую другую категорию — она и
    // станет новой позицией (раньше нужно было попасть выше её центра)
    int target = -1;

    for (int i = 0; i < m_categories.size(); ++i)
    {
        CategoryWidget *other = m_categories.at(i);

        if (!other || other == cat)
            continue;

        // Небольшой «мёртвые» отступы сверху и снизу: без них на
        // границе двух категорий цель скакала туда-сюда и список
        // начинал моргать
        const QRect zone = other->geometry().adjusted(0, 14, 0, -14);

        if (zone.contains(posInContent))
        {
            target = i;
            break;
        }
    }

    // Курсор вне категорий: выше первой — в начало, ниже последней — в конец
    if (target < 0)
    {
        CategoryWidget *first = nullptr;
        CategoryWidget *last  = nullptr;

        for (CategoryWidget *other : std::as_const(m_categories))
        {
            if (!other || other == cat)
                continue;

            if (!first)
                first = other;

            last = other;
        }

        if (first && posInContent.y() < first->geometry().top())
            target = 0;
        else if (last && posInContent.y() > last->geometry().bottom())
            target = m_categories.size() - 1;
        else
            return;
    }

    const int from = m_categories.indexOf(cat);

    if (from < 0 || target < 0 || target == from)
        return;

    // Не чаще, чем раз в 140 мс: иначе при дрожании курсора список
    // перестраивается каждое движение мыши и начинает моргать
    if (m_reorderClock.isValid() && m_reorderClock.elapsed() < 140)
        return;

    m_reorderClock.restart();
    moveCategory(from, target);
}

void AnimeListView::onCategoryDragFinished(CategoryWidget *cat)
{
    if (!cat)
        return;

    m_draggedCategory = nullptr;

    if (m_dragScrollTimer)
    {
        m_dragScrollTimer->stop();
        m_dragScrollDelta = 0;
    }

    if (m_reordering)
    {
        m_reordering = false;
        emit changed();
    }
}

// ============================================================
// Управление категориями
// ============================================================

int AnimeListView::scrollPosition() const
{
    if (!m_scroll || !m_scroll->verticalScrollBar())
        return 0;

    return m_scroll->verticalScrollBar()->value();
}

void AnimeListView::setScrollPosition(int value)
{
    if (!m_scroll || !m_scroll->verticalScrollBar())
        return;

    QScrollBar *bar = m_scroll->verticalScrollBar();
    bar->setValue(qBound(bar->minimum(), value, bar->maximum()));
}

void AnimeListView::revealCategory(CategoryWidget *cat, bool animated)
{
    if (!cat || !m_scroll || !m_content)
        return;

    QScrollBar *bar = m_scroll->verticalScrollBar();

    if (!bar)
        return;

    // Категория только что добавлена — сначала даём раскладке посчитать
    // новые размеры, иначе диапазон прокрутки ещё нулевой
    if (m_contentLayout)
    {
        m_contentLayout->invalidate();
        m_contentLayout->activate();
    }

    if (m_content)
    {
        m_content->adjustSize();
        m_content->updateGeometry();
    }

    // Позиция категории внутри прокручиваемого содержимого
    const int contentTop = cat->mapTo(m_content, QPoint(0, 0)).y();
    const int target = qBound(bar->minimum(), contentTop - 8, bar->maximum());

    if (!animated || !Anim::enabled())
    {
        bar->setValue(target);
        return;
    }

    if (!m_scrollAnimTimer)
    {
        m_scrollAnimTimer = new QTimer(this);
        m_scrollAnimTimer->setTimerType(Qt::PreciseTimer);

        connect(m_scrollAnimTimer, &QTimer::timeout, this, [this]() {
            QScrollBar *scrollBar = m_scroll ? m_scroll->verticalScrollBar()
                                            : nullptr;

            if (!scrollBar)
            {
                m_scrollAnimTimer->stop();
                return;
            }

            const qreal t = qBound(qreal(0.0),
                                   qreal(m_scrollClock.elapsed()) / m_scrollDuration,
                                   qreal(1.0));

            const qreal eased = QEasingCurve(QEasingCurve::OutCubic)
                                    .valueForProgress(t);

            scrollBar->setValue(qRound(m_scrollFrom
                                       + (m_scrollTo - m_scrollFrom) * eased));

            if (t >= 1.0)
                m_scrollAnimTimer->stop();
        });
    }

    m_scrollFrom     = bar->value();
    m_scrollTo       = target;
    m_scrollDuration = qMax(1, 220);

    m_scrollClock.restart();
    m_scrollAnimTimer->setInterval(Anim::frameInterval());
    m_scrollAnimTimer->start();
}

CategoryWidget *AnimeListView::addCategory(const QString &name)
{
    CategoryWidget *cat = new CategoryWidget(name, m_content);

    // Вставляем перед stretch
    Anim::animateLayoutShift(m_content, [&]() {
        m_contentLayout->insertWidget(
            m_contentLayout->count() - 1, // перед stretch
            cat
            );
    });

    m_categories.append(cat);
    cat->setEditMode(m_editMode);
    cat->setBodyCollapsed(m_cardsCollapsed);

    // ---------- Проброс сигналов ----------
    connect(cat, &CategoryWidget::addFolderRequested,
            this, [this](CategoryWidget *c, QPoint pos) {
                emit addFolderToCategoryRequested(c, pos);
            });

    connect(cat, &CategoryWidget::undoBoundaryRequested,
            this, [this]() { emit undoBoundaryRequested(); });

    connect(cat, &CategoryWidget::copyRequested,
            this, [this](CategoryWidget *c) {
                emit copyCategoryRequested(c);
            });

    connect(cat, &CategoryWidget::changed,
            this, &AnimeListView::changed);

    // Перетаскивание категории за ручку
    connect(cat, &CategoryWidget::categoryDragStarted,
            this, &AnimeListView::onCategoryDragStarted);
    connect(cat, &CategoryWidget::categoryDragMoved,
            this, &AnimeListView::onCategoryDragMoved);
    connect(cat, &CategoryWidget::categoryDragFinished,
            this, &AnimeListView::onCategoryDragFinished);

    connect(cat, &CategoryWidget::addAnimeRequested,
            this, &AnimeListView::addAnimeToCategoryRequested);

    connect(cat, &CategoryWidget::renameRequested,
            this, &AnimeListView::renameCategoryRequested);

    connect(cat, &CategoryWidget::deleteRequested,
            this, &AnimeListView::deleteCategoryRequested);

    emit changed();

    return cat;
}

void AnimeListView::removeCategory(CategoryWidget *category)
{
    if (!category) return;
    m_categories.removeAll(category);

    Anim::animateLayoutShift(m_content, [&]() {
        m_contentLayout->removeWidget(category);
        category->hide();
    });

    category->deleteLater();
    emit changed();
}

void AnimeListView::clear()
{
    for (CategoryWidget *cat : std::as_const(m_categories))
    {
        m_contentLayout->removeWidget(cat);
        cat->deleteLater();
    }
    m_categories.clear();

    emit changed();
}

// ============================================================
// Геттеры
// ============================================================

int AnimeListView::categoryCount() const
{
    return m_categories.size();
}

CategoryWidget *AnimeListView::categoryAt(int index) const
{
    if (index < 0 || index >= m_categories.size())
        return nullptr;

    return m_categories[index];
}

CategoryWidget *AnimeListView::categoryByName(const QString &name) const
{
    for (CategoryWidget *cat : m_categories)
    {
        if (cat->name() == name)
            return cat;
    }

    return nullptr;
}

void AnimeListView::relayoutAll()
{
    for (CategoryWidget *cat : categories())
    {
        if (cat)
            cat->relayout();
    }
}

QList<CategoryWidget*> AnimeListView::categories() const
{
    return m_categories;
}

// ============================================================
// Слоты
// ============================================================

void AnimeListView::onAddCategoryClicked()
{
    // Всю работу (диалог + создание) делает MainWindow
    emit addCategoryRequested();
}