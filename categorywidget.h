#ifndef CATEGORYWIDGET_H
#define CATEGORYWIDGET_H

#include <QWidget>
#include <QString>
#include <QList>
#include <QSet>
#include <QPoint>

class QLabel;
class QLineEdit;
class QHBoxLayout;
class QPushButton;
class QContextMenuEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QDropEvent;
class QScrollArea;
class QTimer;
class FlowLayout;
class AnimeCardWidget;
class FolderCardWidget;

class CategoryWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CategoryWidget(const QString &name,
                            QWidget *parent = nullptr);

    // ---------- Название ----------
    QString name() const { return m_name; }
    void    setName(const QString &name);

    // Показывать ли «(N)» рядом с названием
    bool showCount() const { return m_showCount; }
    void setShowCount(bool on);

    // Переименование прямо в заголовке категории (без диалога)
    void startInlineRename();
    bool isRenaming() const { return m_renaming; }

    // Режим редактирования: ручка перетаскивания и правка по клику
    void setEditMode(bool on);
    bool editMode() const { return m_editMode; }

    // Подсветка «категория захвачена» во время перетаскивания
    void setDragging(bool on);

    // Свернуть карточки (режим редактирования категорий)
    void setBodyCollapsed(bool on);

    // ---------- Карточки ----------
    void addCard(AnimeCardWidget *card);
    void removeCard(AnimeCardWidget *card);
    void takeCard(AnimeCardWidget *card);
    void insertCard(AnimeCardWidget *card, int index);
    int  cardCount() const;
    QList<AnimeCardWidget*> cards() const;          // ВСЕ карточки (включая из папок)
    QList<AnimeCardWidget*> directCards() const;    // только прямые (не в папках)

    // ---------- Папки ----------
    void addFolder(FolderCardWidget *folder);
    void removeFolder(FolderCardWidget *folder);
    void takeFolder(FolderCardWidget *folder);
    void insertFolderAt(FolderCardWidget *folder, int index);
    QList<FolderCardWidget*> folders() const;

    // ---------- Внутренний layout ----------
    FlowLayout *bodyLayout() const { return m_bodyLayout; }
    void relayout();

    // ---------- Множественное выделение (рамка, Alt + ЛКМ) ----------
    QList<QWidget*> itemsInRect(const QRect &bodyRect) const;
    void setMultiSelection(const QList<QWidget*> &items);
    void clearMultiSelection();

    // Убрать виджет из выделения, если он удаляется
    void forgetMultiSelected(QWidget *item);
    void cancelMultiSelection();
    QList<QWidget*> multiSelection() const;
    bool isBandSelecting() const { return m_bandSelecting; }

    // Начать выделение по глобальной точке (Alt + ЛКМ по карточке)
    void beginBandSelectFromGlobal(const QPoint &globalPos);

    // Взять пачку: нажали на выделенную карточку
    void armMultiDragFrom(const QPoint &globalPos);

    // Перенести элементы в эту категорию на позицию insertIndex
    // Подсветить перемещённые элементы на 3 секунды
    void flashMovedItems(const QList<QWidget*> &items);

    void moveItemsTo(const QList<QWidget*> &items, int insertIndex,
                     FolderCardWidget *targetFolder = nullptr,
                     bool overFolderCard = false,
                     bool beforeOnly = false);
    int  widgetIndex(QWidget *w) const;
    int  findInsertIndex(const QPoint &pos) const;

    // ---------- Порядок элементов ----------
    QList<QWidget*> orderedWidgets() const;

signals:
    void renameRequested(CategoryWidget *self);
    void deleteRequested(CategoryWidget *self);
    void addAnimeRequested(CategoryWidget *self);
    void addFolderRequested(CategoryWidget *self, QPoint pos);
    void changed();
    void copyRequested(CategoryWidget *self);
    // Началось перетаскивание — запомнить состояние для Ctrl+Z
    void undoBoundaryRequested();

    // Перетаскивание категории за ручку (режим редактирования)
    void categoryDragStarted(CategoryWidget *self);
    void categoryDragMoved(CategoryWidget *self, QPoint globalPos);
    void categoryDragFinished(CategoryWidget *self);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void startMultiDrag();
    FolderCardWidget *folderOf(AnimeCardWidget *card) const;
    void moveBlock(const QList<QWidget*> &items, int insertIndex);
    void removeItemFromLayout(QWidget *item);
    int  insertItemAt(QWidget *item, int at);
    void beginBandSelect(const QPoint &bodyPos);
    void updateBandSelect(const QPoint &bodyPos);
    void finishBandSelect();
    void updateHeader();
    bool isCardInAnyFolder(AnimeCardWidget *card) const;
    FolderCardWidget *folderAtDrop(const QPoint &posInBody) const;
    AnimeCardWidget  *cardAt(const QPoint &posInBody) const;
    void clearFolderDropHighlight();

    // Авто-прокрутка списка, пока карточку держат у края окна
    QScrollArea *findScrollArea() const;
    void         updateAutoScroll(const QPoint &globalPos);
    void         performAutoScroll();

    // Растворяющийся след на месте карточки, которую утащили
    void createFadePlaceholder(QWidget *source);

    // Подсветка категории при перетаскивании в неё.
    // Рисуем сами: setStyleSheet() на контейнере с сотнями карточек
    // заставляет Qt заново пересчитывать стили всего поддерева — это
    // и давало заметную задержку на больших списках
    void setDropActive(bool on);
    bool m_dropActive = false;

    // Переименование в заголовке
    void finishInlineRename(bool apply);
    bool m_renaming  = false;
    bool m_showCount = true;
    bool m_editMode  = false;

    // Множественное выделение (Alt + ЛКМ)
    bool m_bandSelecting = false;
    bool m_multiDragArmed = false;
    bool m_appFilterOn = false;
    QPoint m_multiPressGlobal;
    QPoint m_bandStart;
    QRect  m_bandRect;
    QWidget *m_bandOverlay = nullptr;
    QSet<QWidget*> m_multiSelected;
    // Пока карточки едут, подложка папок может менять форму —
    // перерисовываем тело целиком, иначе видны рывки прямоугольниками
    QTimer *m_backdropRepaintTimer = nullptr;
    QLineEdit   *m_headerEdit = nullptr;
    QLabel      *m_gripLabel  = nullptr;
    QHBoxLayout *m_headerLayout = nullptr;
    bool m_dragging = false;
    bool m_addButtonWasVisible = true;
    bool m_gripDragging = false;
    QPoint m_gripCursorStart;

    QString      m_name;
    QLabel      *m_headerLabel = nullptr;
    QPushButton *m_addButton   = nullptr;
    QWidget     *m_body        = nullptr;
    FlowLayout  *m_bodyLayout  = nullptr;
    AnimeCardWidget *m_highlightedForFolder = nullptr;
    FolderCardWidget *m_highlightedFolder = nullptr;
    QTimer *m_modifierTimer = nullptr;

    QTimer *m_autoScrollTimer = nullptr;
    int     m_autoScrollDelta = 0;

private slots:
    void onFolderOpenStateChanged();
};

#endif // CATEGORYWIDGET_H