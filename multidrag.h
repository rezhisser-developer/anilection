#ifndef MULTIDRAG_H
#define MULTIDRAG_H

#include <QByteArray>
#include <QList>
#include <QString>

class QMimeData;
class QPixmap;
class QWidget;

// MIME-тип для переноса нескольких выделенных элементов
QString multiDragMimeType();

// Данные переноса: количество и указатели (карточки и папки вместе)
QByteArray multiDragPayload(const QList<QWidget*> &items);
QList<QWidget*> multiDragItems(const QMimeData *mime);

// Стопка «под курсором»: не больше пяти, остальные не рисуем
QPixmap multiDragPixmap(const QList<QWidget*> &items);

// Приглушить/вернуть выделенные элементы на время переноса
void multiDragDim(const QList<QWidget*> &items, bool dimmed);

#endif // MULTIDRAG_H
