#include "flowlayout.h"

#include <QWidget>
#include <QWidgetItem>
#include <QtGlobal>

// ============================================================
// Конструктор / деструктор
// ============================================================

FlowLayout::FlowLayout(QWidget *parent, int margin, int hSpacing, int vSpacing)
    : QLayout(parent),
    m_hSpace(hSpacing),
    m_vSpace(vSpacing)
{
    setContentsMargins(margin, margin, margin, margin);
}

FlowLayout::~FlowLayout()
{
    qDeleteAll(itemList);
    itemList.clear();
}

// ============================================================
// QLayout API
// ============================================================

void FlowLayout::addItem(QLayoutItem *item)
{
    itemList.append(item);
    invalidate();
}

int FlowLayout::count() const
{
    return itemList.size();
}

QLayoutItem *FlowLayout::itemAt(int index) const
{
    return itemList.value(index);
}

QLayoutItem *FlowLayout::takeAt(int index)
{
    if (index >= 0 && index < itemList.size())
        return itemList.takeAt(index);

    return nullptr;
}

Qt::Orientations FlowLayout::expandingDirections() const
{
    return {};
}

bool FlowLayout::hasHeightForWidth() const
{
    return true;
}

int FlowLayout::heightForWidth(int width) const
{
    return doLayout(QRect(0, 0, width, 0), true);
}

void FlowLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    doLayout(rect, false);
}

QSize FlowLayout::sizeHint() const
{
    return minimumSize();
}

QSize FlowLayout::minimumSize() const
{
    QSize size;

    for (const QLayoutItem *item : itemList)
        size = size.expandedTo(item->minimumSize());

    const QMargins margins = contentsMargins();

    size += QSize(margins.left() + margins.right(),
                  margins.top() + margins.bottom());

    return size;
}

// ============================================================
// Кастомные операции
// ============================================================

void FlowLayout::insertWidget(int index, QWidget *widget)
{
    if (!widget)
        return;

    addChildWidget(widget);

    if (index < 0 || index > itemList.size())
        index = itemList.size();

    QWidgetItem *item = new QWidgetItem(widget);
    itemList.insert(index, item);

    invalidate();
}

int FlowLayout::indexOfWidget(QWidget *widget) const
{
    if (!widget)
        return -1;

    for (int i = 0; i < itemList.size(); ++i)
    {
        if (itemList[i] && itemList[i]->widget() == widget)
            return i;
    }

    return -1;
}

// ============================================================
// Отступы
// ============================================================

int FlowLayout::horizontalSpacing() const
{
    if (m_hSpace >= 0)
        return m_hSpace;

    return smartSpacing(QStyle::PM_LayoutHorizontalSpacing);
}

int FlowLayout::verticalSpacing() const
{
    if (m_vSpace >= 0)
        return m_vSpace;

    return smartSpacing(QStyle::PM_LayoutVerticalSpacing);
}

// ============================================================
// Внутренние методы
// ============================================================

int FlowLayout::doLayout(const QRect &rect, bool testOnly) const
{
    int left, top, right, bottom;
    getContentsMargins(&left, &top, &right, &bottom);

    QRect effectiveRect = rect.adjusted(+left, +top, -right, -bottom);

    int x = effectiveRect.x();
    int y = effectiveRect.y();
    int lineHeight = 0;

    for (QLayoutItem *item : itemList)
    {
        QWidget *widget = item->widget();

        // Пропускаем скрытые виджеты (например, отфильтрованные поиском).
        // Используем isHidden(), а не isVisible(): последний возвращает
        // false для всех виджетов, пока окно не показано, и layout схлопывается.
        if (widget && widget->isHidden())
            continue;

        // sizeHint() может быть недешёвым (у карточки — свой layout),
        // поэтому считаем его один раз на элемент
        const QSize itemSize = item->sizeHint();

        int spaceX = horizontalSpacing();
        if (spaceX == -1 && widget)
        {
            spaceX = widget->style()->layoutSpacing(
                QSizePolicy::PushButton,
                QSizePolicy::PushButton,
                Qt::Horizontal);
        }

        int spaceY = verticalSpacing();
        if (spaceY == -1 && widget)
        {
            spaceY = widget->style()->layoutSpacing(
                QSizePolicy::PushButton,
                QSizePolicy::PushButton,
                Qt::Vertical);
        }

        int nextX = x + itemSize.width() + spaceX;

        if (nextX - spaceX > effectiveRect.right() && lineHeight > 0)
        {
            x = effectiveRect.x();
            y = y + lineHeight + spaceY;
            nextX = x + itemSize.width() + spaceX;
            lineHeight = 0;
        }

        if (!testOnly)
            item->setGeometry(QRect(QPoint(x, y), itemSize));

        x = nextX;
        lineHeight = qMax(lineHeight, itemSize.height());
    }

    return y + lineHeight - rect.y() + bottom;
}

int FlowLayout::smartSpacing(QStyle::PixelMetric pm) const
{
    QObject *parent = this->parent();

    if (!parent)
        return -1;

    if (parent->isWidgetType())
    {
        QWidget *pw = static_cast<QWidget *>(parent);
        return pw->style()->pixelMetric(pm, nullptr, pw);
    }

    return static_cast<QLayout *>(parent)->spacing();
}
