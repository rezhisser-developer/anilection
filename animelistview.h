#ifndef ANIMELISTVIEW_H
#define ANIMELISTVIEW_H

#include <QWidget>
#include <QPoint>
#include <QTimer>
#include <QElapsedTimer>

class QVBoxLayout;
class QScrollArea;
class QPushButton;
class CategoryWidget;
class AnimeCardWidget;
class FlowLayout;

class AnimeListView : public QWidget
{
    Q_OBJECT

public:
    explicit AnimeListView(QWidget *parent = nullptr);

    // ---------- Управление категориями ----------
    // Позиция прокрутки (чтобы после отмены остаться на том же месте)
    int  scrollPosition() const;
    void setScrollPosition(int value);

    CategoryWidget *addCategory(const QString &name);

    // Прокрутить список к категории (чтобы было видно, куда её добавили)
    void revealCategory(CategoryWidget *cat, bool animated = true);
    void            removeCategory(CategoryWidget *category);
    void            clear();

    int             categoryCount() const;
    CategoryWidget *categoryAt(int index) const;
    CategoryWidget *categoryByName(const QString &name) const;
    QList<CategoryWidget*> categories() const;

    // Пересобрать раскладку всех категорий
    void relayoutAll();

    // Скрыть/показать кнопки под списком (сворачивание панели)
    void setChromeVisible(bool visible);

    // Режим редактирования категорий: правка названий и перетаскивание
    void setEditMode(bool on);
    bool editMode() const { return m_editMode; }

    // Переставить категорию (используется перетаскиванием)
    void moveCategory(int from, int to);

    // Свернуть/развернуть карточки всех категорий (режим редактирования)
    void setCardsCollapsed(bool on);
    bool cardsCollapsed() const { return m_cardsCollapsed; }

signals:
    // ---------- Запросы, которые обрабатывает MainWindow ----------
    void addAnimeToCategoryRequested(CategoryWidget *category);
    void addCategoryRequested();
    void renameCategoryRequested(CategoryWidget *category);
    void deleteCategoryRequested(CategoryWidget *category);
    void copyCategoryRequested(CategoryWidget *category);
    void undoBoundaryRequested();
    void addFolderToCategoryRequested(CategoryWidget *category, QPoint pos);


    // ---------- Что-то изменилось — нужно сохранить ----------
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onAddCategoryClicked();

    void onCategoryDragStarted(CategoryWidget *cat);
    void onCategoryDragMoved(CategoryWidget *cat, QPoint globalPos);
    void onCategoryDragFinished(CategoryWidget *cat);

private:
    QScrollArea *m_scroll        = nullptr;
    QWidget     *m_content       = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QPushButton *m_addCategoryButton = nullptr;
    QPushButton *m_editCategoriesButton = nullptr;
    QPushButton *m_hideCardsButton = nullptr;
    QWidget     *m_hideCardsRow = nullptr;
    QWidget     *m_chrome = nullptr;

    // Автопрокрутка списка при перетаскивании категории
    QTimer *m_dragScrollTimer = nullptr;
    QTimer        *m_scrollAnimTimer = nullptr;
    QElapsedTimer  m_scrollClock;
    int  m_scrollFrom = 0;
    int  m_scrollTo   = 0;
    int  m_scrollDuration = 1;
    int     m_dragScrollDelta = 0;
    void    updateDragAutoScroll(QPoint globalPos);

    bool m_editMode = false;
    bool m_reordering = false;
    bool m_cardsCollapsed = false;
    QElapsedTimer m_reorderClock;
    CategoryWidget *m_draggedCategory = nullptr;

    QList<CategoryWidget*> m_categories;
};

#endif // ANIMELISTVIEW_H