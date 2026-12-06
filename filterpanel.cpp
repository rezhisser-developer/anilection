#include "filterpanel.h"

#include "flowlayout.h"
#include "theme.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace
{

QLabel *makeCaption(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;"
                " letter-spacing: 1px;")
            .arg(Theme::Color::TextSecondary(),
                 QString::number(Theme::Size::FontXS)));

    return label;
}

} // namespace

FilterPanel::FilterPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName("FilterPanel");
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(
        QString(
            "#FilterPanel {"
            "    background-color: %1;"
            "    border: 1px solid %2;"
            "    border-radius: 12px;"
            "}"
            )
            .arg(Theme::Color::DialogBg(), Theme::Color::Border()));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(8);

    // ---------- Заголовок ----------
    auto *title = new QLabel("Фильтры", this);
    title->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontL)));

    layout->addWidget(title);

    m_hint = new QLabel("Клик — включить, повторный — исключить", this);
    m_hint->setWordWrap(true);
    m_hint->setStyleSheet(
        QString("color: %1; font-size: %2px;")
            .arg(Theme::Color::TextSecondary(),
                 QString::number(Theme::Size::FontS)));

    layout->addWidget(m_hint);

    // ---------- Список фасет ----------
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }");

    m_content = new QWidget();
    m_content->setStyleSheet("background: transparent;");

    m_contentLayout = new QVBoxLayout(m_content);
    m_contentLayout->setContentsMargins(0, 0, 8, 0);
    m_contentLayout->setSpacing(10);
    m_contentLayout->addStretch();

    m_scroll->setWidget(m_content);

    layout->addWidget(m_scroll, 1);

    // ---------- Кнопки ----------
    auto *footer = new QHBoxLayout();
    footer->setSpacing(8);

    auto *resetButton = new QPushButton("Сбросить", this);
    resetButton->setFixedHeight(32);
    resetButton->setCursor(Qt::PointingHandCursor);
    resetButton->setStyleSheet(Theme::dialogButtonStyle());

    connect(resetButton, &QPushButton::clicked, this, [this]() {
        m_state.clear();
        refreshChipStyles();
        emit changed();
    });

    auto *doneButton = new QPushButton("Готово", this);
    doneButton->setFixedHeight(32);
    doneButton->setCursor(Qt::PointingHandCursor);
    doneButton->setStyleSheet(Theme::primaryButtonStyle());

    connect(doneButton, &QPushButton::clicked, this, [this]() {
        emit closeRequested();
    });

    footer->addWidget(resetButton);
    footer->addStretch();
    footer->addWidget(doneButton);

    layout->addLayout(footer);

    setFixedWidth(340);
    setMinimumHeight(300);
}

// ============================================================
// Данные
// ============================================================

void FilterPanel::setFacets(const QList<FilterFacet> &facets)
{
    m_facets = facets;
    rebuild();
}

void FilterPanel::setState(const FilterState &state)
{
    m_state = state;
    refreshChipStyles();
}

void FilterPanel::setHintText(const QString &text)
{
    if (m_hint)
        m_hint->setText(text);
}

// ============================================================
// Построение плашек
// ============================================================

void FilterPanel::rebuild()
{
    if (!m_contentLayout)
        return;

    // ---------- Убираем старое ----------
    m_chips.clear();

    while (QLayoutItem *item = m_contentLayout->takeAt(0))
    {
        if (QWidget *widget = item->widget())
            widget->deleteLater();

        delete item;
    }

    // ---------- Строим заново ----------
    for (const FilterFacet &facet : std::as_const(m_facets))
    {
        if (facet.values.isEmpty())
            continue;

        m_contentLayout->addWidget(makeCaption(facet.title, m_content));

        auto *container = new QWidget(m_content);

        auto *flow = new FlowLayout(container, 0, 6, 6);

        for (const QString &value : facet.values)
        {
            auto *button = new QPushButton(container);
            button->setCursor(Qt::PointingHandCursor);
            button->setFlat(true);

            connect(button, &QPushButton::clicked, this,
                    [this, facet, value]() {
                        m_state.cycle(facet.key, value);
                        refreshChipStyles();
                        emit changed();
                    });

            flow->addWidget(button);

            m_chips.append({ facet.key, value, button });
        }

        m_contentLayout->addWidget(container);
    }

    m_contentLayout->addStretch();

    refreshChipStyles();
}

QString FilterPanel::chipText(const QString &value, FilterState::Mode mode)
{
    switch (mode)
    {
    case FilterState::Mode::Include:
        return QStringLiteral("+ %1").arg(value);
    case FilterState::Mode::Exclude:
        return QStringLiteral("− %1").arg(value);
    case FilterState::Mode::Off:
        break;
    }

    return value;
}

QString FilterPanel::chipStyle(FilterState::Mode mode) const
{
    switch (mode)
    {
    case FilterState::Mode::Include:
        return QString(
                   "QPushButton {"
                   "    color: #ffffff;"
                   "    background-color: %1;"
                   "    border-radius: 9px;"
                   "    padding: 4px 10px;"
                   "    font-size: 12px;"
                   "    font-weight: bold;"
                   "    border: 1px solid %2;"
                   "}")
            .arg(Theme::Color::AccentBlue(),
                 Theme::Color::AccentBlueHover());

    case FilterState::Mode::Exclude:
        return QString(
                   "QPushButton {"
                   "    color: #ffffff;"
                   "    background-color: %1;"
                   "    border-radius: 9px;"
                   "    padding: 4px 10px;"
                   "    font-size: 12px;"
                   "    font-weight: bold;"
                   "    border: 1px solid %2;"
                   "}")
            .arg(Theme::Color::Danger(),
                 Theme::Color::DangerHover());

    case FilterState::Mode::Off:
        break;
    }

    // Обычная плашка — как жанры внутри карточки:
    // фон чуть светлее панели, текст обычный светлый
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: %2;"
               "    border: 1px solid transparent;"
               "    border-radius: 9px;"
               "    padding: 4px 10px;"
               "    font-size: 12px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %3;"
               "    border: 1px solid %4;"
               "}")
        .arg(Theme::Color::TextPrimary(),
             Theme::Color::AccentBg(),
             Theme::Color::AccentHover(),
             Theme::Color::AccentBlueBorder());
}

void FilterPanel::refreshChipStyles()
{
    for (const Chip &chip : std::as_const(m_chips))
    {
        if (!chip.button)
            continue;

        const FilterState::Mode mode = m_state.mode(chip.facet, chip.value);

        chip.button->setText(chipText(chip.value, mode));
        chip.button->setStyleSheet(chipStyle(mode));
    }
}

// ============================================================
// Закрытие кликом мимо панели и по Escape
// ============================================================

void FilterPanel::showEvent(QShowEvent *event)
{
    QFrame::showEvent(event);

    m_hideTimer.invalidate();
    raise();

    // Панель — обычный дочерний виджет, поэтому «клик мимо»
    // отслеживаем фильтром событий приложения
    qApp->installEventFilter(this);
}

void FilterPanel::hideEvent(QHideEvent *event)
{
    QFrame::hideEvent(event);

    m_hideTimer.restart();
    qApp->removeEventFilter(this);
}

bool FilterPanel::wasJustHidden(int ms) const
{
    return m_hideTimer.isValid() && m_hideTimer.elapsed() < ms;
}

bool FilterPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonPress)
    {
        auto *mouse = static_cast<QMouseEvent*>(event);

        const QPoint local = mapFromGlobal(mouse->globalPosition().toPoint());

        if (!rect().contains(local))
            emit closeRequested();
    }
    else if (event->type() == QEvent::KeyPress)
    {
        auto *key = static_cast<QKeyEvent*>(event);

        if (key->key() == Qt::Key_Escape)
            emit closeRequested();
    }

    // Событие не съедаем: клик должен дойти до своего виджета
    return QFrame::eventFilter(watched, event);
}
