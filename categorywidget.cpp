#include "categorywidget.h"

#include "animecardwidget.h"
#include "flowlayout.h"
#include "foldercardwidget.h"
#include "theme.h"
#include "animations.h"
#include "multidrag.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QDataStream>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QWheelEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QVBoxLayout>
#include <QAbstractNativeEventFilter>

#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QApplication>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QTimer>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <climits>
#include <utility>
// ============================================================
// Конструктор
// ============================================================

namespace {

#ifdef Q_OS_WIN
// Во время QDrag::exec на Windows работает OLE-цикл, и Qt вообще не
// получает события мыши. Ставим низкоуровневый хук мыши: он живой и в
// этот момент, поэтому колесо крутит список прямо во время переноса
HHOOK          g_wheelHook   = nullptr;
QPointer<QWidget> g_wheelBody;

LRESULT CALLBACK multiDragWheelProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL && g_wheelBody)
    {
        auto *info = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        const int delta = GET_WHEEL_DELTA_WPARAM(info->mouseData);

        QScrollArea *scroll = nullptr;

        for (QWidget *w = g_wheelBody->parentWidget(); w; w = w->parentWidget())
        {
            if (auto *area = qobject_cast<QScrollArea*>(w))
            {
                scroll = area;
                break;
            }
        }

        if (scroll && scroll->verticalScrollBar())
        {
            QScrollBar *bar = scroll->verticalScrollBar();
            bar->setValue(bar->value() - delta);
        }
    }

    return CallNextHookEx(g_wheelHook, code, wParam, lParam);
}

void installDragWheelHook(QWidget *body)
{
    g_wheelBody = body;

    if (!g_wheelHook)
        g_wheelHook = SetWindowsHookEx(WH_MOUSE_LL, multiDragWheelProc,
                                       GetModuleHandle(nullptr), 0);
}

void removeDragWheelHook()
{
    if (g_wheelHook)
        UnhookWindowsHookEx(g_wheelHook);

    g_wheelHook = nullptr;
    g_wheelBody = nullptr;
}
#endif

// Поднимаемся по родителям: под курсором может быть подпись карточки
AnimeCardWidget *cardFromWidget(QWidget *widget)
{
    while (widget)
    {
        if (auto *card = qobject_cast<AnimeCardWidget*>(widget))
            return card;

        widget = widget->parentWidget();
    }

    return nullptr;
}

FolderCardWidget *folderFromWidget(QWidget *widget)
{
    while (widget)
    {
        if (auto *folder = qobject_cast<FolderCardWidget*>(widget))
            return folder;

        widget = widget->parentWidget();
    }

    return nullptr;
}

// Рамка выделения поверх карточек
class BandOverlay : public QWidget
{
public:
    explicit BandOverlay(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QColor accent(Theme::Color::AccentBlue());

        QColor fill = accent;
        fill.setAlpha(45);

        QPainter painter(this);
        painter.fillRect(rect(), fill);
        painter.setPen(QPen(accent, 1));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
};

} // namespace

CategoryWidget::CategoryWidget(const QString &name, QWidget *parent)
    : QWidget(parent),
    m_name(name)
{
    setAcceptDrops(true);
    setObjectName("CategoryWidget");
    setAttribute(Qt::WA_StyledBackground, true);

    setStyleSheet(Theme::categoryWidgetStyle());

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 12, 14, 14);
    outer->setSpacing(10);

    // ---------- Заголовок ----------
    QHBoxLayout *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    header->setSpacing(8);

    m_headerLayout = header;

    // Ручка перетаскивания категории (видна только в режиме
    // редактирования)
    m_gripLabel = new QLabel(QStringLiteral("≡"), this);
    m_gripLabel->setStyleSheet(
        QString("color: %1; font-size: 18px; font-weight: bold;"
                "background: transparent;")
            .arg(Theme::Color::TextSecondary()));
    m_gripLabel->setCursor(Qt::SizeVerCursor);
    m_gripLabel->setToolTip(QStringLiteral("Перетащите, чтобы изменить порядок"));
    m_gripLabel->setFixedWidth(16);
    m_gripLabel->setAlignment(Qt::AlignCenter);
    m_gripLabel->installEventFilter(this);
    m_gripLabel->hide();

    header->addWidget(m_gripLabel);

    m_headerLabel = new QLabel(this);
    m_headerLabel->setStyleSheet(Theme::categoryHeaderStyle());
    // Двойной клик по названию — переименование на месте
    m_headerLabel->installEventFilter(this);

    header->addWidget(m_headerLabel);
    header->addStretch();

    m_addButton = new QPushButton("+", this);
    m_addButton->setFixedSize(30, 30);
    m_addButton->setCursor(Qt::PointingHandCursor);
    m_addButton->setToolTip("Добавить аниме в эту категорию");
    m_addButton->setStyleSheet(Theme::categoryAddButtonStyle());

    header->addWidget(m_addButton);

    outer->addLayout(header);

    // ---------- Тело с карточками ----------
    m_body = new QWidget(this);
    m_body->setStyleSheet("background: transparent;");

    // Поле 6 px: благодаря ему верхний отступ подложки папки
    // в первой строке тоже виден, а не обрезается краем тела
    m_bodyLayout = new FlowLayout(m_body, 6, 12, 12);

    outer->addWidget(m_body);

    // Подложка папок рисуется в теле категории (до карточек)
    m_body->installEventFilter(this);

    // ---------- Сигналы ----------
    connect(m_addButton, &QPushButton::clicked,
            this, [this]() {
                emit addAnimeRequested(this);
            });
    // Таймер для отслеживания Ctrl во время drag —
    // dragMoveEvent не приходит, если мышь стоит на месте
    m_modifierTimer = new QTimer(this);
    m_modifierTimer->setInterval(60);

    connect(m_modifierTimer, &QTimer::timeout,
            this, [this]() {
                if (!m_highlightedForFolder)
                    return;

                bool ctrl = (QApplication::keyboardModifiers()
                             & Qt::ControlModifier);

                if (!ctrl)
                    clearFolderDropHighlight();
            });

    // Авто-прокрутка списка, пока тащат карточку у края окна
    m_autoScrollTimer = new QTimer(this);
    m_autoScrollTimer->setInterval(30);

    connect(m_autoScrollTimer, &QTimer::timeout,
            this, &CategoryWidget::performAutoScroll);

    updateHeader();
}

// ============================================================
// Название и счётчик
// ============================================================

void CategoryWidget::setName(const QString &name)
{
    m_name = name;
    updateHeader();
}

void CategoryWidget::updateHeader()
{
    int count = cardCount();

    QString text = m_name;

    if (count > 0 && m_showCount)
        text += QString("  (%1)").arg(count);

    m_headerLabel->setText(text);
}

// ============================================================
// Инлайн-переименование в заголовке (без отдельного окна)
// ============================================================

void CategoryWidget::startInlineRename()
{
    if (m_renaming)
        return;

    if (!m_headerEdit)
    {
        m_headerEdit = new QLineEdit(m_headerLabel->parentWidget());
        m_headerEdit->setObjectName("CategoryTitleEdit");
        m_headerEdit->setStyleSheet(
            QString("QLineEdit {"
                    "  color: %1;"
                    "  background: %2;"
                    "  border: 1px solid %3;"
                    "  border-radius: 4px;"
                    "  padding: 0 4px;"
                    "  font-size: %4px;"
                    "  font-weight: bold;"
                    "}")
                .arg(Theme::Color::TextPrimary())
                .arg(Theme::Color::CardBg())
                .arg(Theme::Color::Border())
                .arg(Theme::Size::FontL));

        m_headerEdit->setMinimumWidth(220);
        m_headerEdit->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        m_headerEdit->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        m_headerEdit->installEventFilter(this);
        m_headerEdit->clearFocus();
    m_headerEdit->hide();

        // Ставим редактор ровно туда же, где стоит заголовок (после
        // ручки перетаскивания, если она есть)
        if (m_headerLayout)
            m_headerLayout->insertWidget(m_gripLabel ? 1 : 0, m_headerEdit);

        connect(m_headerEdit, &QLineEdit::returnPressed, this, [this]() {
            finishInlineRename(true);
        });

        connect(m_headerEdit, &QLineEdit::editingFinished, this, [this]() {
            finishInlineRename(true);
        });
    }

    m_renaming = true;

    // Та же высота, что у названия — иначе редактор «выше» заголовка
    const int labelHeight = m_headerLabel->height() > 0
                                ? m_headerLabel->height()
                                : m_headerLabel->sizeHint().height();

    m_headerEdit->setFixedHeight(qMax(18, labelHeight));

    // Растягиваем поле вправо до внутреннего отступа категории:
    // кнопку «+» на время правки убираем, чтобы она не мешала
    if (m_addButton)
    {
        m_addButtonWasVisible = m_addButton->isVisible();
        m_addButton->hide();
    }

    int availableWidth = 0;

    QWidget *host = m_headerLabel->parentWidget();

    if (host)
    {
        availableWidth = host->width();

        if (auto *outer = qobject_cast<QVBoxLayout*>(host->layout()))
        {
            const QMargins m = outer->contentsMargins();
            availableWidth -= m.left() + m.right();
        }
    }

    if (m_gripLabel && m_gripLabel->isVisible() && m_headerLayout)
        availableWidth -= m_gripLabel->sizeHint().width() + m_headerLayout->spacing();

    if (availableWidth > 120)
        m_headerEdit->setFixedWidth(availableWidth);

    m_headerEdit->setText(m_name);
    m_headerEdit->selectAll();

    m_headerLabel->hide();
    m_headerEdit->show();
    m_headerEdit->setFocus(Qt::OtherFocusReason);
}

void CategoryWidget::finishInlineRename(bool apply)
{
    if (!m_renaming || !m_headerEdit)
        return;

    // Защита от повторного вызова (editingFinished приходит и при
    // скрытии редактора)
    m_renaming = false;

    const QString text = m_headerEdit->text().trimmed();

    m_headerEdit->hide();
    m_headerLabel->show();

    if (m_addButton && m_addButtonWasVisible)
        m_addButton->show();

    if (apply && !text.isEmpty() && text != m_name)
    {
        m_name = text;
        emit changed();
    }

    updateHeader();
}

void CategoryWidget::setEditMode(bool on)
{
    if (m_editMode == on)
        return;

    m_editMode = on;

    if (m_gripLabel)
        m_gripLabel->setVisible(on);

    // Рамку режима редактирования рисуем сами (paintEvent), а не через
    // stylesheet: смена стиля пересчитывает всё поддерево карточек
    update();

    if (!on && m_renaming)
        finishInlineRename(true);
}

void CategoryWidget::setDragging(bool on)
{
    if (m_dragging == on)
        return;

    m_dragging = on;

    // Ручка становится акцентной, чтобы захват был заметен
    if (m_gripLabel)
    {
        m_gripLabel->setStyleSheet(
            QString("color: %1; font-size: 18px; font-weight: bold;"
                    "background: transparent;")
                .arg(on ? Theme::Color::AccentBlueHover()
                        : Theme::Color::TextSecondary()));
    }

    update();
}

void CategoryWidget::setBodyCollapsed(bool on)
{
    if (!m_body)
        return;

    if (m_body->isVisible() == !on)
        return;

    m_body->setVisible(!on);
    update();
}

void CategoryWidget::setShowCount(bool on)
{
    if (m_showCount == on)
        return;

    m_showCount = on;
    updateHeader();
    emit changed();
}

// ============================================================
// Карточки
// ============================================================

void CategoryWidget::addCard(AnimeCardWidget *card)
{
    if (!card) return;
    Anim::animateLayoutShift(m_body, [&]() {
        m_bodyLayout->addWidget(card);
        card->show(); // <--- Р’РћРў Р¤РОРљРЎ (РІРѕР·РІСЂР°С‰Р°РµРј РІРёРґРёРјРѕСЃС‚СЊ)
    });
    Anim::fadeWidget(card, 0.0, 1.0, Anim::Dur::Slow); // <-- Добавить
    updateHeader();
    emit changed();
}

void CategoryWidget::removeCard(AnimeCardWidget *card)
{
    if (!card) return;

    // Сначала прячем карточку с анимацией
    Anim::fadeWidget(card, 1.0, 0.0, Anim::Dur::Fast, [this, card]() {
        // Когда она исчезла, перестраиваем лэйаут (соседи съезжаются)
        Anim::animateLayoutShift(m_body, [&]() {
            m_bodyLayout->removeWidget(card);
        });
        card->deleteLater();
        updateHeader();
        emit changed();
    });
}

void CategoryWidget::takeCard(AnimeCardWidget *card)
{
    if (!card) return;
    Anim::animateLayoutShift(m_body, [&]() {
        m_bodyLayout->removeWidget(card);
        card->hide();
    });
    updateHeader();
}

void CategoryWidget::insertCard(AnimeCardWidget *card, int index)
{
    if (!card) return;
    Anim::animateLayoutShift(m_body, [&]() {
        if (index < 0 || index > m_bodyLayout->count())
            index = m_bodyLayout->count();
        m_bodyLayout->insertWidget(index, card);
        card->show();
    });
    Anim::fadeWidget(card, 0.0, 1.0, Anim::Dur::Slow); // <-- Добавить
    updateHeader();
    emit changed();
}

QList<AnimeCardWidget*> CategoryWidget::cards() const
{
    QList<AnimeCardWidget*> result;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);

        if (it && it->widget())
        {
            if (auto *card =
                qobject_cast<AnimeCardWidget*>(it->widget()))
            {
                result.append(card);
            }
        }
    }

    return result;
}

QList<AnimeCardWidget*> CategoryWidget::directCards() const
{
    QList<AnimeCardWidget*> result;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);

        if (!it || !it->widget())
            continue;

        auto *card = qobject_cast<AnimeCardWidget*>(it->widget());
        if (!card)
            continue;

        // Пропускаем карточки, которые входят в какую-то папку
        if (isCardInAnyFolder(card))
            continue;

        result.append(card);
    }

    return result;
}

int CategoryWidget::cardCount() const
{
    // Считаем прямые карточки + папки (не содержимое папок).
    // Делаем это парой проходов по layout, а не через isCardInAnyFolder()
    // для каждой карточки — иначе на большой коллекции это O(n²).
    QList<FolderCardWidget*> folderList;
    int cardItems = 0;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);
        QWidget *w = it ? it->widget() : nullptr;

        if (!w)
            continue;

        if (auto *folder = qobject_cast<FolderCardWidget*>(w))
            folderList.append(folder);
        else if (qobject_cast<AnimeCardWidget*>(w))
            ++cardItems;
    }

    if (folderList.isEmpty())
        return cardItems;

    QSet<QWidget*> inFolder;

    for (FolderCardWidget *folder : std::as_const(folderList))
        for (AnimeCardWidget *card : folder->cards())
            inFolder.insert(card);

    int direct = 0;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);
        QWidget *w = it ? it->widget() : nullptr;

        if (w && !inFolder.contains(w)
            && qobject_cast<AnimeCardWidget*>(w))
        {
            ++direct;
        }
    }

    return folderList.size() + direct;
}

// ============================================================
// Папки
// ============================================================

void CategoryWidget::addFolder(FolderCardWidget *folder)
{
    if (!folder) return;
    Anim::animateLayoutShift(m_body, [&]() {
        m_bodyLayout->addWidget(folder);
        folder->show(); // <--- Р’РћРў Р¤РОРљРЎ
        folder->repositionCardsInLayout(); // <--- Возвращаем карточки внутрь папки в лэйаут
    });
    connect(folder, &FolderCardWidget::openStateChanged,
            this, &CategoryWidget::onFolderOpenStateChanged);
    updateHeader();
    emit changed();
}

void CategoryWidget::removeFolder(FolderCardWidget *folder)
{
    if (!folder) return;
    disconnect(folder, &FolderCardWidget::openStateChanged,
               this, &CategoryWidget::onFolderOpenStateChanged);

    Anim::animateLayoutShift(m_body, [&]() {
        for (AnimeCardWidget *card : folder->cards()) {
            m_bodyLayout->removeWidget(card);
            card->deleteLater();
        }
        m_bodyLayout->removeWidget(folder);
        folder->hide();
    });

    folder->deleteLater();
    updateHeader();
    update();
    emit changed();
}

void CategoryWidget::takeFolder(FolderCardWidget *folder)
{
    if (!folder) return;
    disconnect(folder, &FolderCardWidget::openStateChanged,
               this, &CategoryWidget::onFolderOpenStateChanged);

    Anim::animateLayoutShift(m_body, [&]() {
        folder->takeAllFromLayout();
        folder->hide(); // <--- Скрываем саму папку

        // Скрываем карточки внутри неё
        for (AnimeCardWidget *card : folder->cards()) {
            card->hide();
        }
    });

    updateHeader();
    update();
}

void CategoryWidget::insertFolderAt(FolderCardWidget *folder, int index)
{
    if (!folder) return;
    Anim::animateLayoutShift(m_body, [&]() {
        if (index < 0) index = 0;
        if (index > m_bodyLayout->count()) index = m_bodyLayout->count();
        m_bodyLayout->insertWidget(index, folder);
        folder->show(); // <--- Р’РћРў Р¤РОРљРЎ
        folder->repositionCardsInLayout(); // <--- Р’РћРў Р¤РОРљРЎ
    });
    connect(folder, &FolderCardWidget::openStateChanged,
            this, &CategoryWidget::onFolderOpenStateChanged);
    updateHeader();
    emit changed();
}

QList<FolderCardWidget*> CategoryWidget::folders() const
{
    QList<FolderCardWidget*> result;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);

        if (it && it->widget())
        {
            if (auto *f =
                qobject_cast<FolderCardWidget*>(it->widget()))
            {
                result.append(f);
            }
        }
    }

    return result;
}

// ============================================================
// Layout-помощники
// ============================================================

void CategoryWidget::relayout()
{
    if (!m_bodyLayout)
        return;

    // invalidate() только помечает раскладку грязной — Qt может
    // пересчитать её не сразу, и тогда скрытые поиском карточки
    // оставляют за собой пустые места. activate() пересчитывает
    // позиции немедленно, а updateGeometry() — высоту списка.
    m_bodyLayout->invalidate();
    m_bodyLayout->activate();

    if (m_body)
    {
        m_body->updateGeometry();
        m_body->update();
    }

    updateGeometry();
}

int CategoryWidget::widgetIndex(QWidget *w) const
{
    if (!w)
        return -1;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        if (m_bodyLayout->itemAt(i)->widget() == w)
            return i;
    }

    return -1;
}

int CategoryWidget::findInsertIndex(const QPoint &pos) const
{
    int n = m_bodyLayout->count();

    // 1. Курсор внутри карточки → вставляем НА ЕЁ МЕСТО
    for (int i = 0; i < n; ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);
        QWidget *w = it ? it->widget() : nullptr;

        if (!w || !w->isVisible())
            continue;

        if (w->geometry().contains(pos))
            return i;
    }

    // 2. Курсор между карточками → по геометрии
    for (int i = 0; i < n; ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);
        QWidget *w = it ? it->widget() : nullptr;

        if (!w || !w->isVisible())
            continue;

        QRect g = w->geometry();

        if (pos.y() < g.top())
            return i;

        if (pos.y() <= g.bottom() && pos.x() < g.left())
            return i;
    }

    // 3. Ниже последней видимой карточки — сразу за ней.
    // Важно при активном поиске/фильтре: если вернуть конец layout,
    // карточка улетит за все скрытые элементы в самый конец категории
    int lastVisible = -1;

    for (int i = 0; i < n; ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);
        QWidget *w = it ? it->widget() : nullptr;

        if (w && w->isVisible())
            lastVisible = i;
    }

    return lastVisible >= 0 ? lastVisible + 1 : n;
}

QList<QWidget*> CategoryWidget::orderedWidgets() const
{
    QList<QWidget*> result;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *it = m_bodyLayout->itemAt(i);

        if (it && it->widget())
            result.append(it->widget());
    }

    return result;
}

// ============================================================
// Внутренний помощник
// ============================================================

bool CategoryWidget::isCardInAnyFolder(AnimeCardWidget *card) const
{
    if (!card)
        return false;

    // Вызывается на каждое движение мыши при перетаскивании,
    // поэтому без обхода layout (rawCards)
    for (FolderCardWidget *f : folders())
    {
        if (f->rawCards().contains(card))
            return true;
    }

    return false;
}

// ============================================================
// Контекстное меню
// ============================================================

void CategoryWidget::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);

    QAction *addAnimeAction  = menu.addAction("Добавить аниме");
    QAction *addFolderAction = menu.addAction("Создать папку");

    menu.addSeparator();

    QAction *renameAction = menu.addAction("Переименовать категорию");

    QAction *copyAction = menu.addAction("Копировать категорию");

    QAction *showCountAction =
        menu.addAction("Показывать количество карточек");
    showCountAction->setCheckable(true);
    showCountAction->setChecked(m_showCount);

    menu.addSeparator();

    QAction *deleteAction = menu.addAction("Удалить категорию");

    QAction *chosen = menu.exec(event->globalPos());

    if (!chosen)
        return;

    if (chosen == addAnimeAction)
        emit addAnimeRequested(this);
    else if (chosen == addFolderAction)
        emit addFolderRequested(this, event->pos());
    else if (chosen == renameAction)
        startInlineRename();
    else if (chosen == copyAction)
        emit copyRequested(this);
    else if (chosen == showCountAction)
        setShowCount(showCountAction->isChecked());
    else if (chosen == deleteAction)
        emit deleteRequested(this);
}

// ============================================================
// Drag & Drop
// ============================================================

void CategoryWidget::dragEnterEvent(QDragEnterEvent *event)
{
    // Перед перетаскиванием запоминаем состояние — чтобы Ctrl+Z
    // отменял именно это перемещение
    emit undoBoundaryRequested();

    if (event->mimeData()->hasFormat(multiDragMimeType()))
    {
        event->setDropAction(Qt::MoveAction);
        event->accept();
        return;
    }

    if (!event->mimeData()->hasFormat("application/x-animitem"))
        return;

    event->setDropAction(Qt::MoveAction);
    event->accept();

    // Определяем, откуда тащат
    QByteArray data = event->mimeData()->data("application/x-animitem");
    QDataStream stream(&data, QIODevice::ReadOnly);

    QString type;
    quintptr ptr = 0;
    stream >> type;
    stream >> ptr;

    if (type == "card")
    {
        AnimeCardWidget *card = reinterpret_cast<AnimeCardWidget*>(ptr);
        if (!card)
            return;

        // Определяем категорию-владельца карточки.
        // Работает и для обычных карточек, и для карточек из папок,
        // потому что все они физически лежат в layout категории.
        QWidget *p = card->parentWidget();   // m_body
        CategoryWidget *oldCat = nullptr;

        if (p)
        {
            QWidget *pp = p->parentWidget(); // CategoryWidget
            oldCat = qobject_cast<CategoryWidget*>(pp);
        }

        // Если карточка уже в этой категории — не подсвечиваем
        if (oldCat == this)
            return;

        setDropActive(true);
    }
    else if (type == "folder")
    {
        FolderCardWidget *folder = reinterpret_cast<FolderCardWidget*>(ptr);
        if (!folder)
            return;

        // РОС‰РµРј РєР°С‚РµРіРѕСЂРёСЋ-РІР»Р°РґРµР»СЊС†Р° РїР°РїРєРё
        QWidget *p = folder->parentWidget();  // m_body
        CategoryWidget *oldCat = p
                                     ? qobject_cast<CategoryWidget*>(p->parentWidget())
                                     : nullptr;

        // Если папка уже в этой категории — не подсвечиваем
        if (oldCat == this)
            return;

        setDropActive(true);
    }
}

void CategoryWidget::dragMoveEvent(QDragMoveEvent *event)
{
    if (event->mimeData()->hasFormat(multiDragMimeType()))
    {
        event->setDropAction(Qt::MoveAction);
        event->accept();

        // Держат у края — прокручиваем список
        updateAutoScroll(mapToGlobal(event->position().toPoint()));
        return;
    }

    if (!event->mimeData()->hasFormat("application/x-animitem"))
    {
        event->ignore();
        return;
    }

    QByteArray data = event->mimeData()->data("application/x-animitem");
    QDataStream stream(&data, QIODevice::ReadOnly);
    QString type;
    quintptr ptr = 0;
    stream >> type;
    stream >> ptr;

    QPoint localPos = m_body->mapFrom(this, event->position().toPoint());

    Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
    bool ctrl  = (mods & Qt::ControlModifier);
    bool shift = (mods & Qt::ShiftModifier);

    // ---------- Подсветка папки ----------
    // Показываем зелёный фон, только если тащат карточку
    // (не папку), без Shift, и цель — папка.
    FolderCardWidget *targetFolder = nullptr;

    if (type == "card" && !shift && !ctrl)
        targetFolder = folderAtDrop(localPos);

    if (m_highlightedFolder && m_highlightedFolder != targetFolder)
    {
        m_highlightedFolder->setDropHighlight(false);
        m_highlightedFolder = nullptr;
    }

    if (targetFolder)
    {
        targetFolder->setDropHighlight(true);
        m_highlightedFolder = targetFolder;
    }

    // ---------- Подсветка карточки для Ctrl-папки ----------
    if (type == "card" && ctrl)
    {
        AnimeCardWidget *dragged =
            reinterpret_cast<AnimeCardWidget*>(ptr);

        if (dragged)
        {
            AnimeCardWidget *target = cardAt(localPos);

            // Р¤РОРљРЎ: Р•СЃР»Рё РєСѓСЂСЃРѕСЂ РІ Р·Р°Р·РѕСЂРµ, Р±РµСЂРµРј Р±Р»РёР¶Р°Р№С€СѓСЋ РєР°СЂС‚РѕС‡РєСѓ
            if (!target) {
                int idx = findInsertIndex(localPos);
                if (idx >= 0 && idx < m_bodyLayout->count()) {
                    QLayoutItem *it = m_bodyLayout->itemAt(idx);
                    if (it && it->widget()) {
                        target = qobject_cast<AnimeCardWidget*>(it->widget());
                    }
                }
            }

            if (m_highlightedForFolder
                && m_highlightedForFolder != target)
            {
                clearFolderDropHighlight();
            }

            if (target && target != dragged
                && !isCardInAnyFolder(target))
            {
                target->setFolderDropHighlight(true);
                m_highlightedForFolder = target;

                // dragMoveEvent не приходит, пока мышь стоит на месте,
                // поэтому зажатый Ctrl опрашиваем таймером
                m_modifierTimer->start();
            }
        }
    }
    else
    {
        clearFolderDropHighlight();
    }

    event->setDropAction(Qt::MoveAction);
    event->accept();

    // Держат у края окна — плавно прокручиваем список
    updateAutoScroll(mapToGlobal(event->position().toPoint()));
}

void CategoryWidget::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);

    if (m_autoScrollTimer)
    {
        m_autoScrollTimer->stop();
        m_autoScrollDelta = 0;
    }

    if (m_modifierTimer)
        m_modifierTimer->stop();

    clearFolderDropHighlight();

    if (m_highlightedFolder)
    {
        m_highlightedFolder->setDropHighlight(false);
        m_highlightedFolder = nullptr;
    }

    setDropActive(false);
}

void CategoryWidget::dropEvent(QDropEvent *event)
{
    if (m_autoScrollTimer)
    {
        m_autoScrollTimer->stop();
        m_autoScrollDelta = 0;
    }

    setDropActive(false);
    clearFolderDropHighlight();

    if (m_highlightedFolder)
    {
        m_highlightedFolder->setDropHighlight(false);
        m_highlightedFolder = nullptr;
    }

    if (m_modifierTimer)
        m_modifierTimer->stop();

    // ---------- Перенос нескольких выделенных элементов ----------
    if (event->mimeData()->hasFormat(multiDragMimeType()))
    {
        const QList<QWidget*> items = multiDragItems(event->mimeData());

        if (!items.isEmpty())
        {
            const QPoint localPos = m_body->mapFrom(this, event->position().toPoint());

            FolderCardWidget *targetFolder = folderAtDrop(localPos);

            // Курсор был именно над карточкой папки (а не над самой папкой)?
            bool overFolderCard = false;

            if (targetFolder && targetFolder->isOpen())
            {
                for (AnimeCardWidget *card : targetFolder->rawCards())
                {
                    if (!card || card->isHidden())
                        continue;

                    if (card->geometry().adjusted(-4, -4, 4, 4).contains(localPos))
                    {
                        overFolderCard = true;
                        break;
                    }
                }
            }

            // Shift зажат — пачка встаёт ПЕРЕД папкой/карточкой, внутрь не кладём
            const bool beforeOnly =
                (event->modifiers() & Qt::ShiftModifier);

            // Как при одиночном переносе: если курсор на карточке, пачка
            // встаёт ПОСЛЕ неё (карточки меняются местами)
            int insertIndex = findInsertIndex(localPos);

            AnimeCardWidget *underCard = nullptr;

            for (int i = 0; i < m_bodyLayout->count(); ++i)
            {
                QLayoutItem *item = m_bodyLayout->itemAt(i);

                auto *card = item
                                 ? qobject_cast<AnimeCardWidget*>(item->widget())
                                 : nullptr;

                if (!card || items.contains(card) || card->isHidden())
                    continue;

                if (card->geometry().contains(localPos))
                {
                    underCard = card;
                    break;
                }
            }

            if (underCard)
            {
                const int underIdx = m_bodyLayout->indexOfWidget(underCard);

                // Откуда тащим — самый левый индекс среди переносимых
                int minSource = INT_MAX;

                for (QWidget *item : items)
                {
                    const int idx = m_bodyLayout->indexOfWidget(item);

                    if (idx >= 0)
                        minSource = qMin(minSource, idx);
                }

                // Как при одиночном переносе: тянем слева направо —
                // встаём ПОСЛЕ карточки, справа налево — ПЕРЕД ней
                insertIndex = (underIdx < minSource) ? underIdx
                                                     : underIdx + 1;
            }

            moveItemsTo(items, insertIndex, targetFolder,
                        overFolderCard, beforeOnly);
        }

        event->setDropAction(Qt::MoveAction);
        event->accept();
        return;
    }

    if (!event->mimeData()->hasFormat("application/x-animitem"))
        return;

    QByteArray data = event->mimeData()->data("application/x-animitem");
    QDataStream stream(&data, QIODevice::ReadOnly);

    QString type;
    quintptr ptr = 0;
    stream >> type;
    stream >> ptr;

    // ========================================================
    // Ctrl + карточка на карточку → создание папки
    // ========================================================
    bool ctrl = (QApplication::keyboardModifiers() & Qt::ControlModifier);

    if (type == "card" && ctrl)
    {
        AnimeCardWidget *dragged = reinterpret_cast<AnimeCardWidget*>(ptr);
        if (!dragged)
            return;

        QPoint localPos = m_body->mapFrom(this, event->position().toPoint());
        AnimeCardWidget *target = cardAt(localPos);

        // Р¤РОРљРЎ: Р•СЃР»Рё РєСѓСЂСЃРѕСЂ РІ Р·Р°Р·РѕСЂРµ, Р±РµСЂРµРј Р±Р»РёР¶Р°Р№С€СѓСЋ РєР°СЂС‚РѕС‡РєСѓ
        if (!target) {
            int idx = findInsertIndex(localPos);
            if (idx >= 0 && idx < m_bodyLayout->count()) {
                QLayoutItem *it = m_bodyLayout->itemAt(idx);
                if (it && it->widget()) {
                    target = qobject_cast<AnimeCardWidget*>(it->widget());
                }
            }
        }

        if (target && target != dragged && !isCardInAnyFolder(target))
        {
            emit target->createFolderRequested(target, dragged);

            event->setDropAction(Qt::MoveAction);
            event->accept();
            return;
        }
    }

    // ========================================================
    // Всё, что ниже — оборачиваем в анимацию
    // ========================================================

    // Оставляем растворяющийся «след» на месте, откуда карточку утащили:
    // иначе при броске это место пропадает рывком
    if (type == "card")
    {
        auto *sourceCard = reinterpret_cast<AnimeCardWidget*>(ptr);

        if (sourceCard && sourceCard->parentWidget() == m_body)
            createFadePlaceholder(sourceCard);
    }
    else if (type == "folder")
    {
        auto *sourceFolder = reinterpret_cast<FolderCardWidget*>(ptr);

        if (sourceFolder && sourceFolder->parentWidget() == m_body)
            createFadePlaceholder(sourceFolder);
    }

    Anim::animateLayoutShift(m_body, [&]() {

        // ========================================================
        // КАРТОЧКА
        // ========================================================
        if (type == "card")
        {
            AnimeCardWidget *card = reinterpret_cast<AnimeCardWidget*>(ptr);
            if (!card) return;

            QPoint localPos = m_body->mapFrom(this, event->position().toPoint());

            CategoryWidget   *ownerCat    = nullptr;
            FolderCardWidget *ownerFolder = nullptr;

            QWidget *bodyParent = card->parentWidget();
            QWidget *catParent  = bodyParent ? bodyParent->parentWidget() : nullptr;
            ownerCat = qobject_cast<CategoryWidget*>(catParent);

            if (ownerCat)
            {
                for (FolderCardWidget *f : ownerCat->folders())
                {
                    if (f->cards().contains(card))
                    {
                        ownerFolder = f;
                        break;
                    }
                }
            }

            FolderCardWidget *targetFolder = nullptr;
            bool shiftPressed = (QApplication::keyboardModifiers() & Qt::ShiftModifier);

            if (!shiftPressed)
                targetFolder = folderAtDrop(localPos);

            // --- A. Попали в открытую папку ---
            if (targetFolder)
            {
                // Над самой папкой (не над её карточками) — кладём В КОНЕЦ
                bool overFolderCard = false;

                if (targetFolder->isOpen())
                {
                    for (AnimeCardWidget *inner : targetFolder->rawCards())
                    {
                        if (!inner || inner->isHidden())
                            continue;

                        if (inner->geometry().adjusted(-4, -4, 4, 4)
                                .contains(localPos))
                        {
                            overFolderCard = true;
                            break;
                        }
                    }
                }

                // A1. Та же папка
                if (ownerFolder == targetFolder)
                {
                    int insertIdx = findInsertIndex(localPos);

                    if (!overFolderCard)
                    {
                        m_bodyLayout->removeWidget(card);
                        int endIdx = m_bodyLayout->indexOfWidget(targetFolder)
                                     + 1 + targetFolder->cards().size();

                        m_bodyLayout->insertWidget(endIdx, card);
                        targetFolder->refreshAppearance();
                        return;
                    }
                    m_bodyLayout->removeWidget(card);
                    int folderIdx = m_bodyLayout->indexOfWidget(targetFolder);
                    int maxIdx    = folderIdx + 1 + targetFolder->cards().size();

                    if (insertIdx < folderIdx + 1) insertIdx = folderIdx + 1;
                    if (insertIdx > maxIdx) insertIdx = maxIdx;

                    m_bodyLayout->insertWidget(insertIdx, card);
                    targetFolder->refreshAppearance();
                    return;
                }

                // A2. РОР·РІРЅРµ
                if (ownerFolder) ownerFolder->removeCard(card);
                else if (ownerCat && ownerCat != this) ownerCat->takeCard(card);
                else if (ownerCat == this) m_bodyLayout->removeWidget(card);

                // Закрытая папка — карточка просто добавляется в конец
                if (!targetFolder->isOpen())
                {
                    targetFolder->addCard(card);
                    return;
                }

                int folderIdx = m_bodyLayout->indexOfWidget(targetFolder);
                if (folderIdx < 0) folderIdx = m_bodyLayout->count();

                int insertIdx = overFolderCard
                                    ? findInsertIndex(localPos)
                                    : folderIdx + 1 + targetFolder->cards().size();

                int minIdx = folderIdx + 1;
                int maxIdx = folderIdx + 1 + targetFolder->cards().size();

                if (insertIdx < minIdx) insertIdx = minIdx;
                if (insertIdx > maxIdx) insertIdx = maxIdx;

                targetFolder->addCardAt(card, insertIdx);
                return;
            }

            // --- B. Попали ВНЕ папки ---
            int insertIdx = findInsertIndex(localPos);

            if (ownerFolder)
            {
                int fIdx = m_bodyLayout->indexOfWidget(ownerFolder);
                if (fIdx >= 0)
                {
                    int lastIdx = fIdx;
                    for (AnimeCardWidget *c : ownerFolder->cards())
                    {
                        int cIdx = m_bodyLayout->indexOfWidget(c);
                        if (cIdx > lastIdx) lastIdx = cIdx;
                    }
                    if (insertIdx > fIdx && insertIdx <= lastIdx)
                        insertIdx = lastIdx + 1;
                }
            }

            bool protectionTriggered = false;
            for (FolderCardWidget *fld : folders())
            {
                if (fld == ownerFolder || !fld->isOpen()) continue;
                int fIdx = m_bodyLayout->indexOfWidget(fld);
                if (fIdx < 0) continue;

                int lastIdx = fIdx;
                for (AnimeCardWidget *c : fld->cards())
                {
                    int cIdx = m_bodyLayout->indexOfWidget(c);
                    if (cIdx > lastIdx) lastIdx = cIdx;
                }

                if (insertIdx >= fIdx && insertIdx <= lastIdx)
                {
                    if (ownerFolder) insertIdx = fIdx;
                    else insertIdx = lastIdx + 1;
                    protectionTriggered = true;
                    break;
                }
            }

            if (ownerFolder)
            {
                int cardIdx = m_bodyLayout->indexOfWidget(card);
                if (cardIdx >= 0 && cardIdx < insertIdx) insertIdx--;
                ownerFolder->removeCard(card);
            }
            else if (ownerCat && ownerCat != this)
            {
                ownerCat->takeCard(card);
            }
            else if (ownerCat == this)
            {
                // РОРЅРґРµРєСЃ РќР• СѓРјРµРЅСЊС€Р°РµРј: РєР°СЂС‚РѕС‡РєР° РІСЃС‚Р°С‘С‚ РЅР° РјРµСЃС‚Рѕ С‚РѕР№,
                // на которую её бросили (правая сдвигается влево).
                // Уменьшать нужно только когда индекс уже пересчитан
                // защитой папок
                if (protectionTriggered)
                {
                    int cardIdx = m_bodyLayout->indexOfWidget(card);
                    if (cardIdx >= 0 && cardIdx < insertIdx) insertIdx--;
                }
                m_bodyLayout->removeWidget(card);
            }

            for (FolderCardWidget *fld : folders())
            {
                if (fld == ownerFolder || !fld->isOpen()) continue;
                int fIdx = m_bodyLayout->indexOfWidget(fld);
                if (fIdx < 0) continue;

                int lastIdx = fIdx;
                for (AnimeCardWidget *c : fld->cards())
                {
                    int cIdx = m_bodyLayout->indexOfWidget(c);
                    if (cIdx > lastIdx) lastIdx = cIdx;
                }

                if (insertIdx > fIdx && insertIdx <= lastIdx)
                    insertIdx = lastIdx + 1;
            }

            if (insertIdx < 0) insertIdx = 0;
            if (insertIdx > m_bodyLayout->count()) insertIdx = m_bodyLayout->count();

            // Карточка «прилетает» из точки броска, а не из старого места
            card->setProperty("animStartPos",
                              localPos - QPoint(card->width() / 2,
                                                card->height() / 2));

            m_bodyLayout->insertWidget(insertIdx, card);
            card->show();
            return;
        }

        // ========================================================
        // ПАПКА
        // ========================================================
        if (type == "folder")
        {
            FolderCardWidget *folder = reinterpret_cast<FolderCardWidget*>(ptr);
            if (!folder) return;

            QPoint localPos = m_body->mapFrom(this, event->position().toPoint());
            QWidget *p = folder->parentWidget();
            CategoryWidget *oldCat = p ? qobject_cast<CategoryWidget*>(p->parentWidget()) : nullptr;

            int insertIdx = findInsertIndex(localPos);
            bool protectionTriggered = false;

            for (FolderCardWidget *openFolder : folders())
            {
                if (!openFolder->isOpen() || openFolder == folder) continue;
                int openFolderIdx = m_bodyLayout->indexOfWidget(openFolder);
                if (openFolderIdx < 0) continue;

                const QList<AnimeCardWidget*> cards = openFolder->cards();
                int lastIdx = openFolderIdx;
                if (!cards.isEmpty())
                {
                    int firstIdx = m_bodyLayout->indexOfWidget(cards.first());
                    int lastCardIdx = m_bodyLayout->indexOfWidget(cards.last());
                    if (firstIdx >= 0 && lastCardIdx >= 0) lastIdx = lastCardIdx;
                }

                if (insertIdx >= openFolderIdx && insertIdx <= lastIdx + 1)
                {
                    insertIdx = lastIdx + 1;
                    protectionTriggered = true;
                    break;
                }
            }

            if (oldCat == this)
            {
                int srcIdx = m_bodyLayout->indexOfWidget(folder);
                bool moveRight = (insertIdx > srcIdx) && !protectionTriggered;
                int targetIdx = moveRight ? insertIdx + 1 : insertIdx;
                int removedBefore = 0;

                if (srcIdx >= 0 && srcIdx < targetIdx) removedBefore++;
                for (AnimeCardWidget *c : folder->cards())
                {
                    int cIdx = m_bodyLayout->indexOfWidget(c);
                    if (cIdx >= 0 && cIdx < targetIdx) removedBefore++;
                }
                targetIdx -= removedBefore;

                folder->takeAllFromLayout();

                if (targetIdx < 0) targetIdx = 0;
                if (targetIdx > m_bodyLayout->count()) targetIdx = m_bodyLayout->count();

                // Папка «прилетает» из точки броска, как и карточка
                folder->setProperty("animStartPos",
                                    localPos - QPoint(folder->width() / 2,
                                                      folder->height() / 2));

                m_bodyLayout->insertWidget(targetIdx, folder);

                folder->show(); // <--- Р’РћРў Р¤РОРљРЎ
                folder->repositionCardsInLayout(); // <--- Р’РћРў Р¤РОРљРЎ
            }
            else if (oldCat)
            {
                oldCat->takeFolder(folder);
                if (insertIdx < 0) insertIdx = 0;
                if (insertIdx > m_bodyLayout->count()) insertIdx = m_bodyLayout->count();

                folder->setProperty("animStartPos",
                                    localPos - QPoint(folder->width() / 2,
                                                      folder->height() / 2));

                m_bodyLayout->insertWidget(insertIdx, folder);
                folder->show();
                folder->repositionCardsInLayout();
            }
        }
    }); // <-- Закрываем лямбду animateLayoutShift

    updateHeader();
    event->setDropAction(Qt::MoveAction);
    event->accept();
    emit changed();
}
FolderCardWidget *CategoryWidget::folderAtDrop(const QPoint &posInBody) const
{
    // Запас вокруг каждой карточки и папки — чтобы зазоры
    // между карточками тоже считались «внутри»
    constexpr int margin = 6;

    for (FolderCardWidget *folder : folders())
    {
        // Скрытая поиском/фильтром папка не должна ловить дроп:
        // её геометрия осталась от прежнего положения, и карточка
        // улетала в папку, которой на экране нет
        if (folder->isHidden())
            continue;

        // 1. Сама папка
        QRect folderZone = folder->geometry();
        folderZone.adjust(-margin, -margin, margin, margin);

        if (folderZone.contains(posInBody))
            return folder;

        // Карточки — только у открытой папки.
        //    У закрытой карточки скрыты, их геометрия неактуальна.
        if (!folder->isOpen())
            continue;

        // rawCards(): при перетаскивании вызов идёт на каждое движение
        // мыши, полный обход layout тут не нужен
        const QList<AnimeCardWidget*> &cards = folder->rawCards();

        for (AnimeCardWidget *card : std::as_const(cards))
        {
            if (card->isHidden())
                continue;

            QRect cardZone = card->geometry();
            cardZone.adjust(-margin, -margin, margin, margin);

            if (cardZone.contains(posInBody))
                return folder;
        }
    }

    return nullptr;
}
void CategoryWidget::setDropActive(bool on)
{
    if (m_dropActive == on)
        return;

    m_dropActive = on;
    update();
}

// ============================================================
// Растворяющийся след на месте утащенной карточки
// ============================================================

namespace {

// Тёмная «выемка» на месте утащенной карточки. Рисуем сами, без
// stylesheet: установка стиля на новый виджет вызывает пересчёт стилей
// и лишнюю перерисовку — на больших списках это заметный микрорывок
class DragPlaceholderWidget : public QWidget
{
public:
    explicit DragPlaceholderWidget(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        painter.setPen(QPen(QColor(90, 110, 140, 70), 1));
        painter.setBrush(QColor(0, 0, 0, 110));
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
    }
};

} // namespace

void CategoryWidget::createFadePlaceholder(QWidget *source)
{
    if (!source || !m_body)
        return;

    const QRect geometry = source->geometry();

    if (!geometry.isValid() || geometry.isEmpty())
        return;

    auto *ghost = new DragPlaceholderWidget(m_body);
    ghost->setGeometry(geometry);
    ghost->show();
    // Под карточками: сосед, приезжая на это место, ложится поверх
    // растворяющейся «выемки», а не под неё
    ghost->lower();

    // Плавно растворяем — место исчезает не рывком, а мягко
    Anim::fadeWidget(ghost, 1.0, 0.0, 170, [ghost]() { ghost->deleteLater(); });
}

// ============================================================
// Авто-прокрутка списка при перетаскивании
// ============================================================

QScrollArea *CategoryWidget::findScrollArea() const
{
    for (QWidget *w = parentWidget(); w; w = w->parentWidget())
    {
        if (auto *scroll = qobject_cast<QScrollArea*>(w))
            return scroll;
    }

    return nullptr;
}

void CategoryWidget::updateAutoScroll(const QPoint &globalPos)
{
    QScrollArea *scroll = findScrollArea();

    if (!scroll || !m_autoScrollTimer)
        return;

    QWidget *viewport = scroll->viewport();
    const QRect viewportRect(viewport->mapToGlobal(QPoint(0, 0)),
                             viewport->size());

    const int margin = 60;
    int delta = 0;

    if (globalPos.y() < viewportRect.top() + margin)
        delta = -26;
    else if (globalPos.y() > viewportRect.bottom() - margin)
        delta = 26;

    m_autoScrollDelta = delta;

    if (delta == 0)
    {
        m_autoScrollTimer->stop();
    }
    else if (!m_autoScrollTimer->isActive())
    {
        m_autoScrollTimer->start();
    }
}

void CategoryWidget::performAutoScroll()
{
    QScrollArea *scroll = findScrollArea();

    if (!scroll || m_autoScrollDelta == 0)
    {
        m_autoScrollTimer->stop();
        return;
    }

    QScrollBar *bar = scroll->verticalScrollBar();
    const int value = bar->value();
    const int target = qBound(bar->minimum(),
                              value + m_autoScrollDelta,
                              bar->maximum());

    if (target == value)
        return;

    bar->setValue(target);
}

AnimeCardWidget *CategoryWidget::cardAt(const QPoint &posInBody) const{
    for (QWidget *w : orderedWidgets())
    {
        AnimeCardWidget *card = qobject_cast<AnimeCardWidget*>(w);

        // Скрытые карточки не участвуют: их координаты устарели
        if (card && !card->isHidden()
            && card->geometry().contains(posInBody))
        {
            return card;
        }
    }

    return nullptr;
}

void CategoryWidget::clearFolderDropHighlight()
{
    if (m_modifierTimer)
        m_modifierTimer->stop();

    if (m_highlightedForFolder)
    {
        m_highlightedForFolder->setFolderDropHighlight(false);
        m_highlightedForFolder = nullptr;
    }
}

// ============================================================
// Множественное выделение (Alt + ЛКМ)
// ============================================================

QList<QWidget*> CategoryWidget::itemsInRect(const QRect &bodyRect) const
{
    QList<QWidget*> result;

    if (!m_bodyLayout)
        return result;

    for (int i = 0; i < m_bodyLayout->count(); ++i)
    {
        QLayoutItem *item = m_bodyLayout->itemAt(i);
        QWidget *widget = item ? item->widget() : nullptr;

        if (!widget || !widget->isVisible())
            continue;

        const bool selectable =
            qobject_cast<AnimeCardWidget*>(widget)
            || qobject_cast<FolderCardWidget*>(widget);

        if (!selectable)
            continue;

        if (widget->geometry().intersects(bodyRect))
            result.append(widget);
    }

    return result;
}

void CategoryWidget::setMultiSelection(const QList<QWidget*> &items)
{
    QSet<QWidget*> next;

    for (QWidget *item : items)
    {
        if (item)
            next.insert(item);
    }

    if (next == m_multiSelected)
        return;

    for (QWidget *item : std::as_const(m_multiSelected))
    {
        if (!next.contains(item))
        {
            if (auto *card = qobject_cast<AnimeCardWidget*>(item))
                card->setMultiSelected(false);
            else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
                folder->setMultiSelected(false);
        }
    }

    for (QWidget *item : std::as_const(next))
    {
        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
            card->setMultiSelected(true);
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
            folder->setMultiSelected(true);
    }

    m_multiSelected = next;

    // Пока что-то выделено — Escape должен сбрасывать выделение
    if (!m_multiSelected.isEmpty() && !m_appFilterOn)
    {
        m_appFilterOn = true;
        qApp->installEventFilter(this);
    }
}

void CategoryWidget::forgetMultiSelected(QWidget *item)
{
    if (!item || m_multiSelected.isEmpty())
        return;

    if (m_multiSelected.remove(item))
    {
        if (item && item->inherits("AnimeCardWidget"))
            static_cast<AnimeCardWidget*>(item)->setMultiSelected(false);
        else if (item && item->inherits("FolderCardWidget"))
            static_cast<FolderCardWidget*>(item)->setMultiSelected(false);

    }
}

void CategoryWidget::clearMultiSelection()
{
    for (QWidget *item : std::as_const(m_multiSelected))
    {
        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
            card->setMultiSelected(false);
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
            folder->setMultiSelected(false);
    }

    m_multiSelected.clear();

    if (m_appFilterOn)
    {
        m_appFilterOn = false;
        qApp->removeEventFilter(this);
    }
}

QList<QWidget*> CategoryWidget::multiSelection() const
{
    // Порядок — как в раскладке
    QList<QWidget*> result;

    if (m_bodyLayout)
    {
        for (int i = 0; i < m_bodyLayout->count(); ++i)
        {
            QLayoutItem *item = m_bodyLayout->itemAt(i);
            QWidget *widget = item ? item->widget() : nullptr;

            if (widget && m_multiSelected.contains(widget))
                result.append(widget);
        }
    }

    for (QWidget *item : std::as_const(m_multiSelected))
    {
        if (item && !result.contains(item))
            result.append(item);
    }

    return result;
}

void CategoryWidget::beginBandSelectFromGlobal(const QPoint &globalPos)
{
    beginBandSelect(m_body->mapFromGlobal(globalPos));
}

void CategoryWidget::armMultiDragFrom(const QPoint &globalPos)
{
    if (m_multiSelected.isEmpty())
        return;

    m_multiDragArmed   = true;
    m_multiPressGlobal = globalPos;

    multiDragDim(multiSelection(), true);

    if (!m_appFilterOn)
    {
        m_appFilterOn = true;
        qApp->installEventFilter(this);
    }
}

void CategoryWidget::beginBandSelect(const QPoint &bodyPos)
{
    clearMultiSelection();

    m_bandSelecting = true;
    m_bandStart     = bodyPos;
    m_bandRect      = QRect(bodyPos, QSize());

    if (!m_bandOverlay)
        m_bandOverlay = new BandOverlay(m_body);

    m_bandOverlay->setGeometry(QRect(bodyPos, QSize(1, 1)));
    m_bandOverlay->show();
    m_bandOverlay->raise();

    m_appFilterOn = true;
    qApp->installEventFilter(this);
}

void CategoryWidget::updateBandSelect(const QPoint &bodyPos)
{
    m_bandRect = QRect(m_bandStart, bodyPos).normalized();

    // Держат курсор у края — прокручиваем список
    updateAutoScroll(m_body->mapToGlobal(bodyPos));

    if (m_bandOverlay)
    {
        m_bandOverlay->setGeometry(m_bandRect);
        m_bandOverlay->raise();
    }

    QList<QWidget*> items = itemsInRect(m_bandRect);

    // Если папка выделена целиком — её карточки отдельно не выделяем
    for (int i = items.size() - 1; i >= 0; --i)
    {
        auto *card = qobject_cast<AnimeCardWidget*>(items.at(i));

        if (!card)
            continue;

        if (FolderCardWidget *owner = folderOf(card))
        {
            if (items.contains(owner))
                items.removeAt(i);
        }
    }

    setMultiSelection(items);
}


// После скрытия оверлея выделения Qt не присылает Enter виджету под
// курсором: кнопки под мышью остаются без подсветки, пока не уведёшь
// курсор. Заставляем стиль переоценить состояние наведения.
static void refreshHoverUnderCursor()
{
    // После скрытия оверлея Qt не пересчитывает «виджет под курсором»,
    // и кнопка под мышью остаётся без Enter (нет :hover). Настоящее
    // движение мыши заставляет Qt сделать это сам: сдвигаем курсор на
    // пиксель и возвращаем назад. Для глаза незаметно.
    if (!QApplication::activeWindow())
        return;

    const QPoint pos = QCursor::pos();
    QCursor::setPos(pos + QPoint(1, 0));
    QCursor::setPos(pos);
}

void CategoryWidget::finishBandSelect()
{
    m_bandSelecting = false;

    if (m_autoScrollTimer)
        m_autoScrollTimer->stop();

    if (m_bandOverlay)
        m_bandOverlay->hide();

    // Страховка: если неявный захват мыши всё-таки остался
    if (m_body && QWidget::mouseGrabber() == m_body)
        m_body->releaseMouse();

    // Пока есть выделение — фильтр остаётся: он отвечает за снятие
    // выделения кликом по другой карточке и за Escape.
    if (m_multiSelected.isEmpty() && m_appFilterOn && !m_multiDragArmed)
    {
        m_appFilterOn = false;
        qApp->removeEventFilter(this);
    }

    refreshHoverUnderCursor();

    // Ещё раз через цикл событий: оверлей уже скрыт, и следующее
    // движение мыши должно подсветить кнопку нормально
    QTimer::singleShot(0, this, []() { refreshHoverUnderCursor(); });
}

void CategoryWidget::cancelMultiSelection()
{
    m_bandSelecting  = false;
    m_multiDragArmed = false;

    if (m_autoScrollTimer)
        m_autoScrollTimer->stop();

    multiDragDim(multiSelection(), false);

    if (m_bandOverlay)
        m_bandOverlay->hide();

    clearMultiSelection();
}

void CategoryWidget::startMultiDrag()
{
    QList<QWidget*> items = multiSelection();


    m_bandSelecting  = false;
    m_multiDragArmed = false;

    if (m_bandOverlay)
        m_bandOverlay->hide();

    if (m_appFilterOn)
    {
        m_appFilterOn = false;
        qApp->removeEventFilter(this);
    }

    if (items.isEmpty())
        return;

    // Снимаем затемнение на время снимка, иначе карточки в стопке
    // получаются полупрозрачными
    multiDragDim(items, false);

    const QPixmap pixmap = multiDragPixmap(items);

    auto *drag = new QDrag(this);
    auto *mime = new QMimeData();
    mime->setData(multiDragMimeType(), multiDragPayload(items));

    drag->setMimeData(mime);

    if (!pixmap.isNull())
    {
        drag->setPixmap(pixmap);
        drag->setHotSpot(QPoint(pixmap.width() / 2, pixmap.height() / 2));
    }

    multiDragDim(items, true);

#ifdef Q_OS_WIN
    installDragWheelHook(m_body);
#endif

    drag->exec(Qt::MoveAction);

#ifdef Q_OS_WIN
    removeDragWheelHook();
#endif

    multiDragDim(items, false);

    clearMultiSelection();
}

FolderCardWidget *CategoryWidget::folderOf(AnimeCardWidget *card) const
{
    if (!card)
        return nullptr;

    for (FolderCardWidget *folder : folders())
    {
        if (folder->cards().contains(card))
            return folder;
    }

    return nullptr;
}

void CategoryWidget::removeItemFromLayout(QWidget *item)
{
    if (!item)
        return;

    if (auto *card = qobject_cast<AnimeCardWidget*>(item))
    {
        if (FolderCardWidget *owner = folderOf(card))
            owner->removeCard(card);
        else
            m_bodyLayout->removeWidget(card);

        return;
    }

    if (auto *folder = qobject_cast<FolderCardWidget*>(item))
    {
        for (AnimeCardWidget *card : folder->cards())
            m_bodyLayout->removeWidget(card);

        m_bodyLayout->removeWidget(folder);
    }
}

int CategoryWidget::insertItemAt(QWidget *item, int at)
{
    if (!item)
        return at;

    if (auto *card = qobject_cast<AnimeCardWidget*>(item))
    {
        m_bodyLayout->insertWidget(at, card);
        card->show();
        return at + 1;
    }

    if (auto *folder = qobject_cast<FolderCardWidget*>(item))
    {
        m_bodyLayout->insertWidget(at, folder);
        folder->show();
        ++at;

        // Карточки папки идут сразу за ней, чтобы ничего не вклинилось
        if (folder->isOpen())
        {
            for (AnimeCardWidget *card : folder->cards())
            {
                m_bodyLayout->insertWidget(at, card);
                card->show();
                ++at;
            }
        }

        return at;
    }

    return at;
}

void CategoryWidget::moveBlock(const QList<QWidget*> &items, int insertIndex)
{
    if (items.isEmpty() || !m_bodyLayout)
        return;

    QWidget *anchor = nullptr;

    if (insertIndex >= 0 && insertIndex < m_bodyLayout->count())
    {
        QLayoutItem *item = m_bodyLayout->itemAt(insertIndex);
        anchor = item ? item->widget() : nullptr;
    }

    // Внутрь чужой папки не вклиниваемся: ставим перед самой папкой
    if (auto *anchorCard = qobject_cast<AnimeCardWidget*>(anchor))
    {
        if (FolderCardWidget *owner = folderOf(anchorCard))
            anchor = owner;
    }

    // Якорь не может быть одним из переносимых (иначе пачка уедет в конец)
    bool insertAfterAnchor = false;

    if (anchor && items.contains(anchor))
    {
        const int startIdx = m_bodyLayout->indexOfWidget(anchor);

        anchor = nullptr;

        // Сначала ищем следующий неподвижный виджет — ставим перед ним
        for (int i = startIdx + 1; i < m_bodyLayout->count(); ++i)
        {
            QLayoutItem *item = m_bodyLayout->itemAt(i);
            QWidget *candidate = item ? item->widget() : nullptr;

            if (candidate && !items.contains(candidate))
            {
                anchor = candidate;
                break;
            }
        }

        // Если после ничего нет — встанем ПОСЛЕ предыдущего неподвижного
        if (!anchor)
        {
            for (int i = startIdx - 1; i >= 0; --i)
            {
                QLayoutItem *item = m_bodyLayout->itemAt(i);
                QWidget *candidate = item ? item->widget() : nullptr;

                if (candidate && !items.contains(candidate))
                {
                    anchor = candidate;
                    insertAfterAnchor = true;
                    break;
                }
            }
        }
    }

    Anim::animateLayoutShift(m_body, [this, items, anchor, insertAfterAnchor]() {
        for (QWidget *item : items)
            removeItemFromLayout(item);

        int at = anchor ? m_bodyLayout->indexOfWidget(anchor)
                        : m_bodyLayout->count();

        if (at < 0)
            at = m_bodyLayout->count();

        if (anchor && insertAfterAnchor)
            ++at;

        for (QWidget *item : items)
            at = insertItemAt(item, at);

        m_bodyLayout->invalidate();
        m_bodyLayout->activate();
    }, 160);

    relayout();
    emit changed();
}

// Отложенная подсветка: к этому моменту раскладка и стили уже
// устоялись, иначе подсветку сразу перебивает applyBaseStyle()
static void scheduleFlash(QObject *context, CategoryWidget *cat,
                          const QList<QWidget*> &items)
{
    QList<QPointer<QWidget>> tracked;

    for (QWidget *item : items)
        tracked.append(QPointer<QWidget>(item));

    QTimer::singleShot(220, context, [cat, tracked]() {
        QList<QWidget*> alive;

        for (const QPointer<QWidget> &ptr : tracked)
            if (ptr)
                alive.append(ptr.data());

        if (cat && !alive.isEmpty())
            cat->flashMovedItems(alive);
    });
}

// Подсветить перемещённые элементы на 3 секунды — чтобы было видно,
// куда именно они встали
void CategoryWidget::flashMovedItems(const QList<QWidget*> &items)
{
    QList<QPointer<QWidget>> tracked;

    for (QWidget *item : items)
    {
        if (!item)
            continue;

        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
            card->setMultiSelected(true);
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
            folder->setMultiSelected(true);
        else
            continue;

        tracked.append(QPointer<QWidget>(item));
    }

    if (tracked.isEmpty())
        return;

    QTimer::singleShot(2000, this, [this, tracked]() {
        for (const QPointer<QWidget> &ptr : tracked)
        {
            QWidget *item = ptr.data();

            if (!item)
                continue;

            // Если пользователь успел выделить их заново — не трогаем
            if (m_multiSelected.contains(item))
                continue;

            if (auto *card = qobject_cast<AnimeCardWidget*>(item))
                card->setMultiSelected(false);
            else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
                folder->setMultiSelected(false);
        }
    });
}

void CategoryWidget::moveItemsTo(const QList<QWidget*> &items, int insertIndex,
                                 FolderCardWidget *targetFolder,
                                 bool overFolderCard,
                                 bool beforeOnly)
{
    if (items.isEmpty())
        return;

    // Shift: пачка не попадает внутрь папки, а встаёт рядом с целью —
    // с учётом направления, как и обычный перенос
    if (beforeOnly)
    {
        int at = insertIndex;

        if (m_bodyLayout)
        {
            // Самый левый переносимый элемент — чтобы понять направление
            int minSource = INT_MAX;

            for (QWidget *item : items)
            {
                const int idx = m_bodyLayout->indexOfWidget(item);

                if (idx >= 0)
                    minSource = qMin(minSource, idx);
            }

            // Куда нельзя вклиниваться: папка-цель или папка,
            // внутри которой оказалась бы вставка
            FolderCardWidget *blocking = targetFolder;

            if (!blocking && m_bodyLayout)
            {
                FolderCardWidget *owner = nullptr;

                for (int i = at - 1; i >= 0 && i < m_bodyLayout->count(); --i)
                {
                    QLayoutItem *layoutItem = i >= 0 ? m_bodyLayout->itemAt(i)
                                                     : nullptr;

                    auto *card = layoutItem
                                     ? qobject_cast<AnimeCardWidget*>(
                                           layoutItem->widget())
                                     : nullptr;

                    if (!card)
                        continue;

                    owner = folderOf(card);
                    break;
                }

                blocking = owner;
            }

            if (blocking)
            {
                const int folderIdx = m_bodyLayout->indexOfWidget(blocking);

                if (folderIdx >= 0)
                {
                    // Shift — встаём ПЕРЕД папкой (внутрь не кладём).
                    // Карточки внутри папки не входят в раскладку
                    // категории, поэтому прибавлять их количество нельзя:
                    // иначе пачка улетала бы на несколько строк вниз.
                    at = folderIdx;
                }
            }
        }

        moveBlock(items, at);
        scheduleFlash(this, this, items);

        return;
    }

    QList<QWidget*> folderItems;
    QList<QWidget*> cardItems;

    for (QWidget *item : items)
    {
        if (qobject_cast<FolderCardWidget*>(item))
            folderItems.append(item);
        else if (qobject_cast<AnimeCardWidget*>(item))
            cardItems.append(item);
    }

    // ---------- Навели на папку ----------
    if (targetFolder && m_bodyLayout)
    {
        // Папки из выделения — строго ПЕРЕД папкой-целью
        if (!folderItems.isEmpty())
        {
            const int folderIdx = m_bodyLayout->indexOfWidget(targetFolder);

            moveBlock(folderItems, folderIdx >= 0 ? folderIdx
                                                  : m_bodyLayout->count());
        }

        // Обычные карточки — ВНУТРЬ папки
        if (!cardItems.isEmpty())
        {
            const bool targetOpen = targetFolder->isOpen();

            Anim::animateLayoutShift(m_body, [this, cardItems, insertIndex,
                                              targetFolder, targetOpen,
                                              overFolderCard]() {
                int folderIdx = m_bodyLayout->indexOfWidget(targetFolder);

                if (folderIdx < 0)
                    folderIdx = m_bodyLayout->count();

                // Курсор над самой папкой → в конец, над карточкой → на место
                int at = (overFolderCard
                              ? insertIndex
                              : folderIdx + 1 + targetFolder->cards().size());

                for (QWidget *item : cardItems)
                {
                    auto *card = qobject_cast<AnimeCardWidget*>(item);

                    if (!card)
                        continue;

                    removeItemFromLayout(card);

                    if (targetOpen)
                    {
                        // Индекс папки мог сдвинуться после удаления —
                        // пересчитываем на каждой карточке, иначе часть
                        // попадает в начало папки, а часть в конец
                        const int curFolderIdx =
                            m_bodyLayout->indexOfWidget(targetFolder);

                        if (curFolderIdx < 0)
                            continue;

                        const int endIdx = curFolderIdx + 1
                                           + targetFolder->cards().size();

                        int insertAt = overFolderCard ? at : endIdx;

                        if (insertAt < curFolderIdx + 1)
                            insertAt = curFolderIdx + 1;
                        if (insertAt > endIdx)
                            insertAt = endIdx;

                        targetFolder->addCardAt(card, insertAt);

                        at = insertAt + 1;
                    }
                    else
                    {
                        targetFolder->addCard(card);
                    }
                }

                m_bodyLayout->invalidate();
                m_bodyLayout->activate();
            }, 160);

            targetFolder->refreshAppearance();
            relayout();
            emit changed();

            // Подсветку ставим после того, как устоятся стили карточек
            scheduleFlash(this, this, cardItems);
        }

        return;
    }

    // ---------- Навели на обычное место ----------
    moveBlock(items, insertIndex);
    scheduleFlash(this, this, items);
}

bool CategoryWidget::eventFilter(QObject *watched, QEvent *event)
{
    // Навели курсор на категорию — включаем слежение за мышью.
    // Постоянно фильтр держать нельзя: категорий много
    if (watched == m_body)
    {
        if (event->type() == QEvent::Enter)
        {
            if (!m_appFilterOn)
            {
                m_appFilterOn = true;
                qApp->installEventFilter(this);
            }
        }
        else if (event->type() == QEvent::Leave)
        {
            if (!m_bandSelecting && !m_multiDragArmed
                && m_multiSelected.isEmpty())
            {
                m_appFilterOn = false;
                qApp->removeEventFilter(this);
            }
        }
    }

    // ---------- Множественное выделение и перенос пачки ----------
    // Фильтр стоит на приложении, поэтому watched — это получатель
    // события (карточка, тело, кнопка…), а не qApp
    // Нажатие на пустое место тела категории — рамка выделения.
    // Фильтр на m_body постоянный, поэтому работает сколько угодно раз
    if (watched == m_body)
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto *me = static_cast<QMouseEvent*>(event);

            if (me->button() == Qt::LeftButton
                && !(me->modifiers() & Qt::AltModifier))
            {
                // На карточке или папке рамку не начинаем: клик должен
                // работать как обычно (открыть папку, взять карточку)
                QWidget *under = QApplication::widgetAt(
                    me->globalPosition().toPoint());

                if (cardFromWidget(under) || folderFromWidget(under))
                    return false;

                beginBandSelect(me->pos());
                return true;
            }
        }
        else if (event->type() == QEvent::MouseMove && m_bandSelecting)
        {
            auto *me = static_cast<QMouseEvent*>(event);
            updateBandSelect(me->pos());
            return true;
        }
        else if (event->type() == QEvent::MouseButtonRelease && m_bandSelecting)
        {
            finishBandSelect();

            // Важно: событие НЕ съедаем. Иначе виджет под курсором не
            // получает release, неявный захват мыши остаётся, и Qt
            // перестаёт присылать Enter — кнопки теряют подсветку
            return false;
        }
        else if (event->type() == QEvent::Enter)
        {
            if (!m_appFilterOn && !m_multiSelected.isEmpty())
            {
                m_appFilterOn = true;
                qApp->installEventFilter(this);
            }
        }
    }

    if (m_appFilterOn && watched != m_body)
    {
        // Колесо мыши во время выделения — прокручиваем список
        if (event->type() == QEvent::Wheel && m_bandSelecting)
        {
            auto *we = static_cast<QWheelEvent*>(event);

            if (QScrollArea *scroll = findScrollArea())
            {
                QScrollBar *bar = scroll->verticalScrollBar();

                if (bar)
                {
                    bar->setValue(bar->value()
                                  - we->angleDelta().y());
                    updateAutoScroll(m_body->mapToGlobal(
                        m_body->mapFromGlobal(we->globalPosition().toPoint())));
                    return true;
                }
            }
        }

        if (event->type() == QEvent::KeyPress)
        {
            auto *ke = static_cast<QKeyEvent*>(event);

            if (ke->key() == Qt::Key_Escape)
            {
                cancelMultiSelection();
                return true;
            }
        }
        else if (event->type() == QEvent::MouseButtonPress)
        {
            auto *me = static_cast<QMouseEvent*>(event);

            const QPoint globalPos = me->globalPosition().toPoint();
            QWidget *under = QApplication::widgetAt(globalPos);

            AnimeCardWidget  *cardUnder   = cardFromWidget(under);
            FolderCardWidget *folderUnder = folderFromWidget(under);

            // «Внутри категории» определяем по координатам тела: под
            // курсором может оказаться и карточка, и промежуток между ними
            const QPoint bodyPos = m_body->mapFromGlobal(globalPos);
            const bool insideBody = m_body->rect().contains(bodyPos);

            const bool alt = (me->modifiers() & Qt::AltModifier);

            // ЛКМ по уже выделенному элементу — берём пачку
            QWidget *itemUnder = static_cast<QWidget*>(cardUnder);

            if (!itemUnder)
                itemUnder = static_cast<QWidget*>(folderUnder);


            if (me->button() == Qt::LeftButton && itemUnder
                && m_multiSelected.contains(itemUnder) && !alt)
            {
                m_multiDragArmed  = true;
                m_multiPressGlobal = globalPos;

                multiDragDim(multiSelection(), true);
                return true;
            }

            // Клик мимо выделенных элементов — снимаем обводку
            if (!m_multiSelected.isEmpty())
                clearMultiSelection();

            Q_UNUSED(insideBody);
        }
        else if (event->type() == QEvent::MouseMove)
        {
            auto *me = static_cast<QMouseEvent*>(event);

            if (m_bandSelecting)
            {
                updateBandSelect(m_body->mapFromGlobal(
                    me->globalPosition().toPoint()));
                return true;
            }

            if (m_multiDragArmed)
            {
                const QPoint delta = me->globalPosition().toPoint()
                                     - m_multiPressGlobal;

                if (delta.manhattanLength() > 6)
                {
                    m_multiDragArmed = false;
                    startMultiDrag();
                    return true;
                }
            }
        }
        else if (event->type() == QEvent::MouseButtonRelease)
        {
            if (m_bandSelecting)
            {
                finishBandSelect();
                return true;
            }

            if (m_multiDragArmed)
            {
                // Нажали и отпустили без движения — просто снимаем затемнение
                m_multiDragArmed = false;
                multiDragDim(multiSelection(), false);
                return true;
            }
        }
    }

    // Двойной клик по названию — редактирование на месте
    if (watched == m_headerLabel && event->type() == QEvent::MouseButtonDblClick)
    {
        startInlineRename();
        return true;
    }

    // В режиме редактирования достаточно одного клика по названию
    if (watched == m_headerLabel && m_editMode
        && event->type() == QEvent::MouseButtonRelease)
    {
        auto *me = static_cast<QMouseEvent*>(event);

        if (me->button() == Qt::LeftButton)
        {
            startInlineRename();
            return true;
        }
    }

    // Ручка перетаскивания категории
    if (watched == m_gripLabel)
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto *me = static_cast<QMouseEvent*>(event);

            if (me->button() == Qt::LeftButton)
            {
                m_gripDragging = true;
                m_gripCursorStart = me->globalPosition().toPoint();
                QApplication::setOverrideCursor(Qt::ClosedHandCursor);
                setDragging(true);
                emit categoryDragStarted(this);
                return true;
            }
        }
        else if (event->type() == QEvent::MouseMove && m_gripDragging)
        {
            auto *me = static_cast<QMouseEvent*>(event);
            emit categoryDragMoved(this, me->globalPosition().toPoint());
            return true;
        }
        else if (event->type() == QEvent::MouseButtonRelease && m_gripDragging)
        {
            m_gripDragging = false;
            QApplication::restoreOverrideCursor();
            setDragging(false);
            emit categoryDragFinished(this);
            return true;
        }
    }

    // Esc отменяет переименование
    if (m_headerEdit && watched == m_headerEdit && event->type() == QEvent::KeyPress)
    {
        auto *ke = static_cast<QKeyEvent*>(event);

        if (ke->key() == Qt::Key_Escape)
        {
            finishInlineRename(false);
            return true;
        }
    }

    // Подложка папок рисуется в теле категории — то есть до карточек,
    // поэтому при их движении не остаётся «дыр». В отличие от отрисовки
    // в самой категории перерисовывается только область тела
    if (watched == m_body && event->type() == QEvent::Paint)
    {
        // Идёт сдвиг карточек — просим полную перерисовку на следующем
        // кадре, чтобы подложка папки не «рассыпалась» на прямоугольники
        if (Anim::layoutShiftActive(m_body))
        {
            if (!m_backdropRepaintTimer)
            {
                m_backdropRepaintTimer = new QTimer(this);
                m_backdropRepaintTimer->setSingleShot(true);
                m_backdropRepaintTimer->setInterval(12);

                connect(m_backdropRepaintTimer, &QTimer::timeout, this, [this]() {
                    if (!m_body)
                        return;

                    m_body->update();

                    if (Anim::layoutShiftActive(m_body))
                        m_backdropRepaintTimer->start();
                });
            }

            if (!m_backdropRepaintTimer->isActive())
                m_backdropRepaintTimer->start();
        }

        QPainter painter(m_body);
        painter.setRenderHint(QPainter::Antialiasing, true);

        for (FolderCardWidget *fld : folders())
        {
            if (!fld || fld->parentWidget() != m_body || !fld->hasBackdrop())
                continue;

            QPainterPath path;
            bool any = false;

            for (const QRect &row : fld->backdropRects())
            {
                const QRect r = row.intersected(m_body->rect());

                if (r.isEmpty())
                    continue;

                path.addRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5),
                                    Theme::Size::RadiusLarge,
                                    Theme::Size::RadiusLarge);
                any = true;
            }

            if (!any)
                continue;

            path.setFillRule(Qt::WindingFill);

            // Склеиваем отдельные прямоугольники в один контур: иначе
            // на стыках видны швы и «квадратики» от сглаживания
            path = path.simplified();

            QColor fill(Theme::Color::FolderBg());
            fill.setAlphaF(fill.alphaF()
                           * qBound(qreal(0.0), fld->backdropAlpha(), qreal(1.0)));

            painter.fillPath(path, fill);
        }
    }

    return QWidget::eventFilter(watched, event);
}

void CategoryWidget::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);

    // В режиме редактирования — пунктирная рамка вокруг категории,
    // чтобы было видно, что её можно таскать и переименовывать.
    // Во время перетаскивания рамка становится сплошной и толще —
    // сразу понятно, какую категорию держишь
    if (m_editMode || m_dragging)
    {
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setBrush(Qt::NoBrush);

        QPen pen(QColor(Theme::Color::AccentBlueHover()));

        if (m_dragging)
        {
            pen.setStyle(Qt::SolidLine);
            pen.setWidth(2);
        }
        else
        {
            pen.setStyle(Qt::DashLine);
            pen.setWidth(1);
        }

        painter.setPen(pen);

        const qreal radius = Theme::Size::RadiusXL;
        const qreal inset = m_dragging ? 2.0 : 1.5;

        painter.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset),
                                radius, radius);
    }
    painter.setRenderHint(QPainter::Antialiasing);

    const int margin = 6;

    // Рамка «сюда можно бросить» (раньше задавалась через stylesheet)
    if (m_dropActive)
    {
        QPainter border(this);
        border.setRenderHint(QPainter::Antialiasing, true);
        border.setBrush(Qt::NoBrush);
        border.setPen(QPen(QColor(Theme::Color::AccentBlueHover()), 1));

        const qreal radius = Theme::Size::RadiusXL;

        border.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
                               radius, radius);
    }
}

void CategoryWidget::onFolderOpenStateChanged()
{
    // Перерисовать фон категории — иначе синяя подложка
    // остаётся после закрытия папки
    update();
}
