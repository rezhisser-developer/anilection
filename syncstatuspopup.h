#ifndef SYNCSTATUSPOPUP_H
#define SYNCSTATUSPOPUP_H

#include <QWidget>
#include <QSet>
#include <QString>

class QCheckBox;

// Небольшая всплывающая панель с галочками: какие статусы синхронизировать.
//
// Важно: это не QMenu, а окно с флагом Qt::Popup — поэтому клик по галочке
// НЕ закрывает панель. Закрывается только кликом вне её или по Escape.
class SyncStatusPopup : public QWidget
{
    Q_OBJECT

public:
    explicit SyncStatusPopup(QWidget *parent = nullptr);

    void setStatuses(const QSet<QString> &statuses);

signals:
    // Набор выбранных статусов (ключи Shikimori: watching, completed, ...)
    void statusesChanged(const QSet<QString> &statuses);

private:
    void applyAll(bool on);

    struct Item
    {
        QString      key;
        QCheckBox   *box = nullptr;
    };

    QList<Item> m_items;
};

#endif // SYNCSTATUSPOPUP_H
