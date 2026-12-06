#include "multidrag.h"

#include <QDataStream>
#include <QGraphicsOpacityEffect>
#include <QIODevice>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QWidget>

// ============================================================
// MIME для нескольких элементов
// ============================================================

QString multiDragMimeType()
{
    return QStringLiteral("application/x-animitem-multi");
}

QByteArray multiDragPayload(const QList<QWidget*> &items)
{
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);

    stream << qint32(items.size());

    for (QWidget *item : items)
        stream << reinterpret_cast<quintptr>(item);

    return data;
}

QList<QWidget*> multiDragItems(const QMimeData *mime)
{
    QList<QWidget*> result;

    if (!mime || !mime->hasFormat(multiDragMimeType()))
        return result;

    QByteArray data = mime->data(multiDragMimeType());
    QDataStream stream(&data, QIODevice::ReadOnly);

    qint32 count = 0;
    stream >> count;

    for (int i = 0; i < count && !stream.atEnd(); ++i)
    {
        quintptr ptr = 0;
        stream >> ptr;

        if (ptr)
            result.append(reinterpret_cast<QWidget*>(ptr));
    }

    return result;
}

// ============================================================
// Картинка переноса: стопка, максимум пять
// ============================================================

QPixmap multiDragPixmap(const QList<QWidget*> &items)
{
    if (items.isEmpty())
        return QPixmap();

    constexpr int maxShown = 5;
    constexpr int stepX    = 14;
    constexpr int stepY    = 10;
    constexpr int pad      = 6;

    QList<QWidget*> shown;

    for (QWidget *item : items)
    {
        if (!item)
            continue;

        shown.append(item);

        if (shown.size() >= maxShown)
            break;
    }

    if (shown.isEmpty())
        return QPixmap();

    const QSize itemSize = shown.first()->size();

    const int count = shown.size();

    QPixmap pixmap(itemSize.width() + stepX * (count - 1) + pad * 2,
                   itemSize.height() + stepY * (count - 1) + pad * 2);

    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);

    for (int i = 0; i < count; ++i)
        painter.drawPixmap(pad + i * stepX, pad + i * stepY, shown.at(i)->grab());

    return pixmap;
}

// ============================================================
// Затемнение выделенных элементов
// ============================================================

void multiDragDim(const QList<QWidget*> &items, bool dimmed)
{
    for (QWidget *item : items)
    {
        if (!item)
            continue;

        if (dimmed)
        {
            if (item->graphicsEffect())
                continue;

            auto *effect = new QGraphicsOpacityEffect(item);
            effect->setOpacity(0.45);
            item->setGraphicsEffect(effect);
        }
        else if (qobject_cast<QGraphicsOpacityEffect*>(item->graphicsEffect()))
        {
            item->setGraphicsEffect(nullptr);
        }
    }
}
