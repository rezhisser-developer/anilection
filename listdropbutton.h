#ifndef LISTDROPBUTTON_H
#define LISTDROPBUTTON_H

#include <QPushButton>
#include <QPoint>
#include <QString>

class QMouseEvent;
class QTimer;
class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QDropEvent;
class QLabel;
class QLineEdit;

class ListDropButton : public QPushButton
{
    Q_OBJECT

public:
    explicit ListDropButton(const QString &text,
                            QWidget *parent = nullptr);

    void setActive(bool active);
    bool isActive() const { return m_active; }

    // Текст кнопки (название + счётчик). Рисуется отдельной меткой,
    // чтобы длинные названия переносились по словам на новую строку
    void    setDisplayText(const QString &text);
    QString displayText() const { return m_text; }

    // Переименование прямо в кнопке, без диалога
    void startInlineRename(const QString &plainName);

    // На время анимации панели не пересчитываем перенос текста:
    // иначе счётчик прыгает на другую строку и обратно
    void setLayoutFrozen(bool frozen);
    void refreshLabelLayout();
    bool isRenaming() const { return m_editing; }

signals:
    // Карточка/папка брошена на эту кнопку
    void itemDroppedOnList(ListDropButton *button,
                           const QString &type,
                           quintptr ptr);

    // Другую кнопку-список перетащили на эту
    void listDroppedOnList(ListDropButton *source,
                           ListDropButton *target);

    // На кнопку навели пачку и держат — пора открыть этот список
    void hoveredForOpen(ListDropButton *button);

    // На кнопку сбросили пачку выделенных элементов
    void multiDropped(ListDropButton *button, const QList<QWidget*> &items);

    // Пользователь закончил переименование (только при подтверждении)
    void renameCommitted(ListDropButton *button, const QString &newName);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool   m_active = false;
    QPoint m_dragStartPos;
    QTimer *m_openTimer = nullptr;

    QLabel    *m_label = nullptr;
    QLineEdit *m_edit  = nullptr;
    QString    m_text;
    bool       m_editing  = false;
    bool       m_inLayout = false;
    bool       m_frozen   = false;

    void applyStyle();
    void applyHoverStyle();
    void relayoutLabel();
    void finishRename(bool apply);
};

#endif // LISTDROPBUTTON_H
