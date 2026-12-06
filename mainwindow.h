#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QString>
#include <QVector>
#include <QHash>
#include <QSet>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QElapsedTimer>
#include <QEasingCurve>

#include "collectionio.h"
#include "collectionstore.h"
#include "filterstate.h"
#include "shikimoriinfo.h"
#include "shikimorirates.h"

#include <functional>

class QLabel;
class QPushButton;
class QStackedWidget;
class QLineEdit;
class QVBoxLayout;
class QScrollArea;
class QCloseEvent;
class QEvent;
class QResizeEvent;
class QKeyEvent;
class QShowEvent;

// Плавная анимация размера (ширины/высоты) на кадровом таймере
class SizeAnimator : public QObject
{
    Q_OBJECT

public:
    enum Mode
    {
        FixedWidth,     // setFixedWidth(value)
        MaxHeight,      // максимальная высота (для строк в layout)
        ResizeHeight    // resize() по высоте (для «плавающих» панелей)
    };

    SizeAnimator(QWidget *widget, Mode mode, QObject *parent);

    void start(int from, int to, int duration,
               std::function<void()> onFinished = nullptr);

    // Вызывается на каждом кадре — чтобы «привязанные» элементы
    // (например, треугольник) ехали вместе с анимацией
    void setStepCallback(std::function<void()> callback);

    // Кривая анимации (по умолчанию OutCubic)
    void setEasing(QEasingCurve::Type type);

private:
    void apply(int value);
    void step();

    QPointer<QWidget> m_widget;
    Mode              m_mode = FixedWidth;
    QEasingCurve::Type m_easingType = QEasingCurve::OutCubic;
    QTimer            m_timer;
    QElapsedTimer     m_clock;
    int               m_from = 0;
    int               m_to = 0;
    int               m_duration = 1;
    std::function<void()> m_onFinished;
    std::function<void()> m_onStep;
};
class QNetworkAccessManager;
class QTimer;

class SettingsDialog;
class ListDropButton;
class SyncStatusPopup;
class StatsSpinner;
class AnimeListView;
class CategoryWidget;
class AnimeCardWidget;
class FolderCardWidget;
class FilterPanel;
class ShikimoriAuth;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // ========================================================
    // Данные
    // ========================================================

    struct ListEntry
    {
        QString name;
        AnimeListView  *view   = nullptr;
        ListDropButton *button = nullptr;
        FilterState     filter;   // фильтры живут отдельно для каждого списка
        bool            showCount = true;  // показывать «(N)» у названия
    };

    QVector<ListEntry> m_lists;

    // ========================================================
    // Виджеты основного окна
    // ========================================================

    // Левая панель
    QWidget        *m_listsContainer = nullptr;
    QVBoxLayout    *m_listsLayout    = nullptr;
    QScrollArea *m_listsScroll = nullptr;
    QPushButton    *m_newListButton  = nullptr;
    QPushButton    *m_authButton     = nullptr;
    QPushButton    *m_syncButton     = nullptr;

    // Правая панель
    QLabel         *m_pageTitle   = nullptr;
    QLineEdit      *m_searchBox   = nullptr;
    QStackedWidget *m_listStack   = nullptr;
    QPushButton    *m_syncListButton = nullptr;

    // Фильтры
    QPushButton *m_filterButton = nullptr;
    QPushButton *m_statsButton = nullptr;
    QPushButton *m_statsLocalButton = nullptr;
    QPushButton *m_statsShikiButton = nullptr;

    // Источник статистики: из приложения или из профиля Shikimori
    bool m_statsFromShikimori = false;
    bool m_statsOnlyFetch = false;          // запросили данные только для статистики
    bool m_statsRatesReady = false;
    bool m_statsRetryDone = false;
    StatsSpinner *m_statsSpinner = nullptr;
    QHash<int, ShikimoriRate> m_statsRates; // данные профиля

    void setStatsSource(bool fromShikimori);
    void refreshStatsFromRates();
    void requestStatsFromShikimori();
    QWidget     *m_statsPage = nullptr;
    void showStatistics();
    void refreshStatistics();
    void updateStatsAvatar();
    void setStatsLoading(bool loading);
    QWidget *buildStatisticsPage();
    FilterPanel *m_filterPanel  = nullptr;

    // Нижняя панель кнопок (можно свернуть треугольником)
    QWidget     *m_leftPanel          = nullptr;
    QPushButton *m_leftToggleButton   = nullptr;
    bool         m_leftCollapsed      = false;
    QWidget     *m_rightPanel         = nullptr;
    QWidget     *m_bottomBar          = nullptr;
    int          m_bottomBarFullHeight = 45;
    class SizeAnimator *m_leftAnim    = nullptr;
    class SizeAnimator *m_bottomAnim  = nullptr;
    class SizeAnimator *m_filterAnim  = nullptr;
    QWidget     *m_fullscreenButtons = nullptr;
    bool m_filterClosing = false;
    QPushButton *m_addAnimeButton     = nullptr;
    QPushButton *m_mergeFoldersButton = nullptr;
    QPushButton *m_bottomToggleButton = nullptr;
    bool         m_bottomCollapsed    = false;

    void setBottomPanelCollapsed(bool collapsed, bool persist = true);

    // Треугольник живёт в левом поле, над кнопкой «+ Добавить категорию»
    void positionBottomToggle();
    void positionLeftToggle();
    void positionFullscreenButtons();
    void updateFullscreenButtons();
    void setLeftPanelCollapsed(bool collapsed, bool persist = true);

    // На время анимации панелей: замораживаем раскладку карточек и
    // текст списков, а по окончании плавно разводим карточки
    void freezeCardLayouts(bool frozen);
    void freezeListLabels(bool frozen);
    void animateCardLayouts();

    // ========================================================
    // Обёртки
    // ========================================================

    QString getInputText(const QString &title,
                         const QString &label,
                         const QString &initialText = QString());
    bool    confirmDelete(const QString &title,
                       const QString &text);

    // ========================================================
    // Shikimori / синхронизация
    // ========================================================

    ShikimoriAuth          *m_auth    = nullptr;
    QNetworkAccessManager  *m_network = nullptr;

    bool    m_syncInProgress      = false;

    AnimeListView *m_syncTargetList = nullptr;
    QPushButton *m_settingsButton = nullptr;
    // ========================================================
    // Работа со списками
    // ========================================================

    // Создать список и сразу дать ввести имя (как кнопка «+ Новый список»)
    void newListInline();
    void switchListByDelta(int delta);

    void addList(const QString &name);
    void switchToList(AnimeListView *view);
    void renameList(ListDropButton *button);
    void deleteList(ListDropButton *button);

    void handleDropOnList(ListDropButton *button,
                          const QString &type,
                          quintptr ptr);
    void handleListReorder(ListDropButton *source,
                           ListDropButton *target);

    void updateListCounter(AnimeListView *view);
    void updateAllCounters();

    ListEntry *findEntryByButton(ListDropButton *button);
    ListEntry *findEntryByView(AnimeListView *view);
    ListEntry *findEntryByName(const QString &name);

    // ========================================================
    // Работа с аниме и папками
    // ========================================================

    // Перенести элементы в список (в его последнюю категорию, в конец)
    void moveItemsToView(AnimeListView *view, const QList<QWidget*> &items);

    void addAnimeToView(AnimeListView *view,
                        CategoryWidget *presetCategory = nullptr);
    void editCard(AnimeCardWidget *card);
    void deleteCard(AnimeCardWidget *card);

    // Большая карточка аниме. editMode == true — сразу с редактором
    void showCardDetails(AnimeCardWidget *card, bool editMode = false);

    void handleCreateFolder(AnimeCardWidget *target,
                            AnimeCardWidget *dragged);

    // Реакция на открытие/закрытие папки — нужно для сохранения
    void handleFolderOpenChanged(FolderCardWidget *folder, bool open);

    void connectCardSignals(AnimeCardWidget *card);
    void connectFolderSignals(FolderCardWidget *folder,
                              CategoryWidget *cat);

    AnimeCardWidget *createCardFromJson(const QJsonObject &obj);

    // ========================================================
    // Поиск и фильтры
    // ========================================================

    void applySearch(const QString &query, AnimeListView *view);

    // Пересчитать поиск/фильтр после изменения содержимого папки
    void refreshSearchForWidget(QWidget *item);

    // Кэш «жанры/студии/тип/год» для карточек: нужен фильтрам
    QHash<int, ShikimoriAnimeInfo> m_animeInfo;
    bool m_infoLoading = false;

    void showFilterPanel();
    void hideFilterPanelAnimated();
    void setFullScreenMode(bool on);

    // Состояние окна до входа в полный экран
    bool   m_wasMaximizedBeforeFullscreen = false;
    QRect  m_geometryBeforeFullscreen;
    void applyCurrentFilters();

    void rebuildFilterPanel(AnimeListView *view);
    void updateFilterButton(AnimeListView *view);
    FilterState filterFor(AnimeListView *view);

    // Догрузка данных для фильтров (пачками по 50 id)
    void ensureAnimeInfoForView(AnimeListView *view,
                                const std::function<void()> &onDone = {});
    void requestAnimeInfoBatch(AnimeListView *view, const QList<int> &ids,
                               int offset);

    // Что выполнить, когда данные догрузятся
    std::function<void()> m_infoCallback;

    // ========================================================
    // Объединение связанных аниме в папки
    // ========================================================

    void showMergeFoldersDialog(AnimeListView *view);
    int  mergeRelatedIntoFolders(AnimeListView *view,
                                    CategoryWidget *onlyCategory = nullptr);

    QList<AnimeCardWidget*> allCardsOf(AnimeListView *view) const;
    QHash<QString, QStringList> cardFilterValues(AnimeCardWidget *card) const;

    // ========================================================
    // Кнопки
    // ========================================================

    void setActiveButton(ListDropButton *button);
    void applyButtonStyle(ListDropButton *button, bool active);

    // ========================================================
    // Синхронизация с Shikimori
    // ========================================================

    void syncWithShikimori();
    void syncCurrentListWithShikimori(AnimeListView *view);
    void applyShikimoriRates(const QJsonArray &rates);
    void applyShikimoriRatesToList(const QJsonArray &rates,
                                   AnimeListView *view);

    // Общий импорт записей Shikimori. Какую категорию взять под запись,
    // решает вызывающая сторона. Возвращает число созданных карточек.
    int  importRates(
        const QList<ShikimoriRate> &rates,
        const std::function<CategoryWidget *(const ShikimoriRate &)> &categoryFor,
        const QString &progressText,
        const QString &windowTitle);

    // Включает/выключает кнопки синхронизации и меняет их подписи
    void setSyncBusy(bool busy);

    // ========================================================
    // Сохранение / загрузка
    // ========================================================

    // Пути к данным живут в CollectionStore — здесь только удобные обёртки
    QString dataDir() const
    { return CollectionStore::dataDir(); }

    QString collectionFilePath() const
    { return CollectionStore::collectionFilePath(); }

    QString postersDir() const
    { return CollectionStore::postersDir(); }

    QString thumbsDir() const
    { return CollectionStore::thumbsDir(); }

    QString posterFilePath(int shikimoriId) const
    { return CollectionStore::posterFilePath(shikimoriId); }

    QString thumbFilePath(int shikimoriId) const
    { return CollectionStore::thumbFilePath(shikimoriId); }

    // Путь к постеру в виде, пригодном для хранения в JSON
    QString portablePosterPath(const QString &path) const
    { return CollectionStore::portablePosterPath(path); }

    // Отложенное сохранение: склеивает серию изменений в одну запись
    // Какие статусы синхронизировать (пусто = все)
    SyncStatusPopup *m_statusPopup = nullptr;

    QSet<QString> m_syncStatuses;
    void loadSyncStatuses();
    void saveSyncStatuses();
    bool isSyncStatusEnabled(const QString &status) const;

    // Показать панель статусов рядом с шестерёнкой
    void showStatusPopupAt(QWidget *anchor, bool upward);

    QTimer *m_saveTimer = nullptr;
    void    scheduleSave();

    // Поиск с задержкой, чтобы не перестраивать сетку на каждый символ
    QTimer *m_searchTimer = nullptr;

    // ---------- Отмена действий и буфер обмена ----------
    // Списки, ещё не заполненные после отмены (заполняются при переходе)
    // Готовые виджеты карточек: при отмене переиспользуются,
    // чтобы не создавать их заново (это и давало задержку)
    static QString cardKey(int id, const QString &russianName);

    QHash<QString, QJsonObject> m_pendingLists;

    QList<QJsonObject> m_undoStack;
    QList<QJsonObject> m_redoStack;
    QJsonObject        m_lastSnapshot;
    bool               m_restoring = false;

    QJsonArray  m_clipItems;
    QJsonObject m_clipCategory;
    QJsonObject m_clipList;
    QString     m_clipKind;      // "items" | "category" | "list"
    bool        m_clipCut = false;

    // true, пока идёт loadCollection() — в это время файл не перезаписываем
    bool m_loading = false;

    void saveCollection();
    void writeCollectionFile(const QJsonObject &root);

    // ---------- Отмена и буфер обмена ----------
    // Запомнить состояние ПЕРЕД действием (шаг Ctrl+Z)
    void beginUndoStep();
    void undoLastAction();
    void redoLastAction();
    void copySelection();
    void cutSelection();
    // Delete: удалить выделенное или то, что под курсором
    void deleteSelectionOrCursor();
    void pasteClipboard();
    void copyCategoryToClipboard(CategoryWidget *cat);
    void copyListToClipboard(AnimeListView *view);
    void restoreFromSnapshot(const QJsonObject &root);

    QList<QWidget*> currentSelection() const;
    QWidget *itemUnderCursor() const;
    CategoryWidget *categoryUnderCursor(QPoint *bodyPos = nullptr) const;
    CategoryWidget *currentCategoryForPaste() const;
    QJsonObject itemToJson(QWidget *item) const;
    QJsonArray  itemsToJson(const QList<QWidget*> &items) const;
    void syncCategoryWithJson(CategoryWidget *cat, const QJsonArray &targetItems);

    void pasteItemsInto(CategoryWidget *cat, const QJsonArray &items,
                        int index = -1);
    QString uniqueCategoryName(AnimeListView *view, const QString &base) const;
    QString uniqueListName(const QString &base) const;

    bool loadCollection();

    // Собирает коллекцию в JSON (используется и сохранением, и экспортом)
    QJsonObject buildCollectionJson() const;

    // Загружает коллекцию из JSON. merge == true — добавляет к текущей
    // (так работает импорт резервной копии), иначе строит с нуля
    void applyCollectionJson(const QJsonObject &root, bool merge);

    // ========================================================
    // Экспорт / импорт
    // ========================================================

    void exportCollectionInteractive(QWidget *parent);
    void importCollectionInteractive(QWidget *parent);

    QList<CollectionItem> collectItems() const;
    int                   totalAnimeCount() const;

    void importItems(const QList<CollectionItem> &items,
                     const QString &sourceName,
                     QWidget *parent);

    // Докачивает постеры по Shikimori id (для импортированных записей).
    // force == true — перекачать заново, даже если файл уже в кэше.
    void ensurePostersForIds(const QList<int> &ids, QWidget *parent,
                             bool force = false);

    // Перекачать постеры всей коллекции в исходном формате/качестве
    void refreshPostersInteractive(QWidget *parent);

    // ========================================================
    // Масштаб интерфейса (Ctrl + / Ctrl - / Ctrl 0)
    // ========================================================

    int     m_zoomPercent    = 100;
    QTimer *m_zoomApplyTimer = nullptr;
    QTimer *m_zoomHideTimer  = nullptr;
    QLabel *m_zoomLabel      = nullptr;

    void stepZoom(int direction);
    void applyZoom(int percent);
    void showZoomOverlay();
};

#endif // MAINWINDOW_H