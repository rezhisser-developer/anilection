#include "listdropbutton.h"
#include "theme.h"
#include "multidrag.h"

#include <QApplication>
#include <QDataStream>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QTimer>
#include <QLabel>
#include <QLineEdit>
#include <QKeyEvent>
#include <QResizeEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>

// ============================================================
// Конструктор
// ============================================================

ListDropButton::ListDropButton(const QString &text, QWidget *parent)
    : QPushButton(QString(), parent)
{
    setAcceptDrops(true);

    // Без фокуса: иначе после клика Qt рисует белую пунктирную рамку
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_MacShowFocusRect, false);

    // Текст рисуем отдельной меткой: QPushButton не умеет переносить
    // длинные названия по словам
    m_label = new QLabel(this);
    m_label->setWordWrap(true);
    m_label->setTextFormat(Qt::PlainText);
    m_label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);

    m_text = text;
    m_label->setText(text);

    // Пачку над кнопкой держат — через мгновение откроем этот список
    m_openTimer = new QTimer(this);
    m_openTimer->setSingleShot(true);
    m_openTimer->setInterval(700);

    connect(m_openTimer, &QTimer::timeout, this, [this]() {
        if (!m_active)
            emit hoveredForOpen(this);
    });

    applyStyle();
}

void ListDropButton::setDisplayText(const QString &text)
{
    m_text = text;

    if (m_label)
        m_label->setText(text);

    relayoutLabel();
}

// Раскладываем метку внутри кнопки с теми же отступами, что в стиле,
// и подгоняем высоту кнопки под перенесённый текст
void ListDropButton::setLayoutFrozen(bool frozen)
{
    m_frozen = frozen;
}

void ListDropButton::refreshLabelLayout()
{
    relayoutLabel();
}

void ListDropButton::relayoutLabel()
{
    if (!m_label || m_inLayout || m_frozen)
        return;

    m_inLayout = true;

    const int padH = 12;
    const int padV = 12;

    const int avail = qMax(40, width() - 2 * padH);

    int textH = m_label->heightForWidth(avail);

    if (textH <= 0)
        textH = m_label->sizeHint().height();

    const QRect textRect(padH, padV, avail, textH);

    if (m_label->geometry() != textRect)
        m_label->setGeometry(textRect);

    const int total = textH + 2 * padV;

    if (height() != total)
        setFixedHeight(total);

    if (m_editing && m_edit)
        m_edit->setGeometry(QRect(padH - 4, padV - 2,
                                  avail + 8, qMax(24, textH + 4)));

    m_inLayout = false;
}

void ListDropButton::resizeEvent(QResizeEvent *event)
{
    QPushButton::resizeEvent(event);
    relayoutLabel();
}

// Двойной клик не переименовывает — только через контекстное меню,
// чтобы не было случайных срабатываний
void ListDropButton::mouseDoubleClickEvent(QMouseEvent *event)
{
    event->accept();
}

// ============================================================
// Публичные методы
// ============================================================

void ListDropButton::setActive(bool active)
{
    m_active = active;
    applyStyle();
}

// ============================================================
// Стили
// ============================================================

void ListDropButton::applyStyle()
{
    const QString labelColor = m_active ? Theme::Color::TextPrimary()
                                        : Theme::Color::TextSecondary();

    if (m_label)
    {
        m_label->setStyleSheet(
            QString("QLabel { color: %1; background: transparent;"
                    "font-size: %2px; font-weight: %3; }")
                .arg(labelColor)
                .arg(Theme::Size::FontL)
                .arg(m_active ? "bold" : "normal"));
    }

    if (m_active)
    {
        setStyleSheet(
            QString(
                "QPushButton {"
                "    color: %1;"
                "    background-color: %2;"
                "    border: none;"
                "    text-align: left;"
                "    padding: 12px;"
                "    font-size: %3px;"
                "    font-weight: bold;"
                "    border-radius: %4px;"
                "    outline: none;"
                "}"
                "QPushButton:focus { outline: none; }"
                )
                .arg(Theme::Color::TextPrimary())
                .arg(Theme::Color::AccentBg())
                .arg(Theme::Size::FontL)
                .arg(Theme::Size::RadiusMedium)
            );
    }
    else
    {
        setStyleSheet(Theme::withHoverProperty(Theme::listDropButtonStyle()));
    }
}

void ListDropButton::applyHoverStyle()
{
    setStyleSheet(Theme::listDropButtonHoverStyle());
}

// ============================================================
// Переименование прямо в кнопке
// ============================================================

void ListDropButton::startInlineRename(const QString &plainName)
{
    if (m_editing)
        return;

    if (!m_edit)
    {
        m_edit = new QLineEdit(this);
        m_edit->setFrame(false);
        m_edit->setStyleSheet(
            QString("QLineEdit {"
                    "  color: %1;"
                    "  background: %2;"
                    "  border: none;"
                    "  border-radius: %3px;"
                    "  padding: 2px 4px;"
                    "  font-size: %4px;"
                    "}")
                .arg(Theme::Color::TextPrimary())
                .arg(Theme::Color::SurfaceHover())
                .arg(Theme::Size::RadiusMedium)
                .arg(Theme::Size::FontL));

        m_edit->installEventFilter(this);

        connect(m_edit, &QLineEdit::returnPressed, this, [this]() {
            finishRename(true);
        });

        connect(m_edit, &QLineEdit::editingFinished, this, [this]() {
            finishRename(true);
        });

        m_edit->hide();
    }

    m_editing = true;

    m_edit->setText(plainName);
    m_edit->selectAll();

    if (m_label)
        m_label->hide();

    relayoutLabel();

    m_edit->show();
    m_edit->setFocus(Qt::OtherFocusReason);
}

void ListDropButton::finishRename(bool apply)
{
    if (!m_editing || !m_edit)
        return;

    m_editing = false;

    const QString text = m_edit->text().trimmed();

    m_edit->hide();

    m_edit->clearFocus();

    if (m_label)
        m_label->show();

    relayoutLabel();

    if (apply && !text.isEmpty())
        emit renameCommitted(this, text);
}

bool ListDropButton::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_edit && event->type() == QEvent::KeyPress)
    {
        auto *ke = static_cast<QKeyEvent*>(event);

        if (ke->key() == Qt::Key_Escape)
        {
            finishRename(false);
            return true;
        }
    }

    return QPushButton::eventFilter(watched, event);
}
// ============================================================
// Drag & Drop
// ============================================================

void ListDropButton::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(multiDragMimeType()))
    {
        event->setDropAction(Qt::MoveAction);
        event->accept();
        applyHoverStyle();

        if (m_openTimer && !m_active)
            m_openTimer->start();

        return;
    }

    if (event->mimeData()->hasFormat("application/x-animitem")
        || event->mimeData()->hasFormat("application/x-listbutton"))
    {
        event->setDropAction(Qt::MoveAction);
        event->accept();
        applyHoverStyle();

        // Карточку или папку держат над списком — откроем его,
        // чтобы можно было положить в конкретную категорию
        if (m_openTimer && !m_active)
            m_openTimer->start();
    }
}

void ListDropButton::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->mimeData()->hasFormat("application/x-animitem")
        || event->mimeData()->hasFormat("application/x-listbutton"))
    {
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }
}

void ListDropButton::dragLeaveEvent(QDragLeaveEvent *event)
{
    if (m_openTimer)
        m_openTimer->stop();

    QPushButton::dragLeaveEvent(event);
    applyStyle();   // возвращаем базовый стиль
}

void ListDropButton::dropEvent(QDropEvent *event)
{
    applyStyle();

    if (m_openTimer)
        m_openTimer->stop();

    // ---------- Пачка выделенных элементов ----------
    if (event->mimeData()->hasFormat(multiDragMimeType()))
    {
        const QList<QWidget*> items = multiDragItems(event->mimeData());

        if (!items.isEmpty())
            emit multiDropped(this, items);

        event->setDropAction(Qt::MoveAction);
        event->accept();
        return;
    }

    // ---------- Перестановка списков ----------
    if (event->mimeData()->hasFormat("application/x-listbutton"))
    {
        QByteArray data = event->mimeData()->data("application/x-listbutton");
        QDataStream stream(&data, QIODevice::ReadOnly);

        quintptr ptr = 0;
        stream >> ptr;

        ListDropButton *source = reinterpret_cast<ListDropButton*>(ptr);

        if (source && source != this)
        {
            emit listDroppedOnList(source, this);
        }

        event->setDropAction(Qt::MoveAction);
        event->accept();
        return;
    }

    // ---------- Карточки / папки ----------
    if (!event->mimeData()->hasFormat("application/x-animitem"))
        return;

    QByteArray data = event->mimeData()->data("application/x-animitem");
    QDataStream stream(&data, QIODevice::ReadOnly);

    QString type;
    quintptr ptr = 0;
    stream >> type;
    stream >> ptr;

    if (type.isEmpty() || ptr == 0)
        return;

    emit itemDroppedOnList(this, type, ptr);

    event->setDropAction(Qt::MoveAction);
    event->accept();
}

// ============================================================
// Запуск перетаскивания списка
// ============================================================

void ListDropButton::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_dragStartPos = event->pos();

    QPushButton::mousePressEvent(event);
}

void ListDropButton::mouseMoveEvent(QMouseEvent *event)
{
    if (!(event->buttons() & Qt::LeftButton))
        return;

    if ((event->pos() - m_dragStartPos).manhattanLength()
        < QApplication::startDragDistance())
        return;

    // Временно сбрасываем «активность», чтобы grab() не тянул
    // серый фон за активной кнопкой
    bool wasActive = m_active;

    if (wasActive)
    {
        m_active = false;
        applyStyle();
    }

    // Снимок кнопки с закруглёнными углами: обычный grab() даёт
    // прямоугольник без скругления, а в списке кнопки скруглённые
    const QPixmap shot = grab();

    QPixmap pixmap(int(width() * devicePixelRatioF()),
                   int(height() * devicePixelRatioF()));
    pixmap.setDevicePixelRatio(devicePixelRatioF());
    pixmap.fill(Qt::transparent);

    {
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);

        QPainterPath path;
        const qreal radius = Theme::Size::RadiusMedium;
        path.addRoundedRect(QRectF(0, 0, width(), height()), radius, radius);
        painter.setClipPath(path);
        painter.drawPixmap(QPointF(0, 0), shot);
    }

    if (wasActive)
    {
        m_active = true;
        applyStyle();
    }

    QDrag *drag = new QDrag(this);
    QMimeData *mime = new QMimeData();

    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << reinterpret_cast<quintptr>(this);
    mime->setData("application/x-listbutton", data);

    drag->setMimeData(mime);
    drag->setPixmap(pixmap);
    drag->setHotSpot(event->pos());

    drag->exec(Qt::MoveAction);
}