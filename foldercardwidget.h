#ifndef FOLDERCARDWIDGET_H
#define FOLDERCARDWIDGET_H

#include <QEasingCurve>
#include <QElapsedTimer>
#include <QFrame>
#include <QList>
#include <QPointer>
#include <QPoint>
#include <QRect>

class QLabel;
class QLineEdit;
class QTimer;
class QContextMenuEvent;
class QMouseEvent;
class QEnterEvent;
class QEvent;

class AnimeCardWidget;

class FolderCardWidget : public QFrame
{
    Q_OBJECT

private:
    // Нужны встроенным методам ниже, поэтому объявлены раньше них
    bool       m_titleExpanded = false;
    bool       m_renaming = false;
    bool       m_multiSel = false;
    QLineEdit *m_nameEdit = nullptr;

public:
    explicit FolderCardWidget(QWidget *parent = nullptr);
    ~FolderCardWidget() override;

    QString name() const { return m_name; }
    void setName(const QString &name);

    // Переименование прямо на названии папки, без диалога
    void startInlineRename();
    bool isRenaming() const { return m_renaming; }

    // Выделение в режиме множественного выбора
    void setMultiSelected(bool on);
    bool isMultiSelected() const { return m_multiSel; }

    // Показывать название целиком (переносом на несколько строк)
    bool titleExpanded() const { return m_titleExpanded; }
    void setTitleExpanded(bool expanded);

    void addCard(AnimeCardWidget *card);
    void addCardAt(AnimeCardWidget *card, int layoutIndex);
    void removeCard(AnimeCardWidget *card);
    QList<AnimeCardWidget*> cards() const;

    // Уникальный id папки (для точной отмены)
    void    setUid(const QString &uid) { m_uid = uid; }
    QString uid() const { return m_uid; }

    // Забыть карточки, не удаляя их (их забирает пул для отмены)
    void releaseCards() { m_cards.clear(); }
    int cardCount() const;

    // Быстрый доступ без обхода layout — когда порядок не важен
    // (например, при отрисовке подложки: там всё равно сортировка по координатам)
    const QList<AnimeCardWidget*> &rawCards() const { return m_cards; }

    bool isOpen() const { return m_open; }
    // Идёт ли сейчас волна открытия/закрытия (видимостью карточек
    // управляет она, а не фильтр/поиск)
    bool waveActive() const { return m_waveActive; }
    // instant — не анимировать (нужно при старте перетаскивания папки:
    // карточки должны убраться сразу, иначе они «висят» на экране, пока
    // папку уже тащат, и на их месте остаётся пустое пространство)
    void setOpen(bool open, bool instant = false);
    void toggleOpen();

    // Подложка рисуется контейнером (категорией) по этим данным:
    // строки в координатах тела категории + прозрачность 0..1
    qreal backdropAlpha() const { return m_backdropAlpha; }
    QList<QRect> backdropRects() const;
    bool hasBackdrop() const { return m_backdropAlpha > 0.01; }

    void setDropHighlight(bool on);

    void takeAllFromLayout();

    void refreshAppearance();
    void finishInlineRename(bool apply);
    void applyTitleLayout();
    // Возвращает карточкам прежний порядок в раскладке
    // Запоминает текущий (визуальный) порядок карточек в модели
    void syncOrderFromLayout();

    void restoreCardOrder(const QList<AnimeCardWidget*> &order,
                          int folderIndexBefore);
    void repositionCardsInLayout();

    static constexpr int CardWidth    = 150;
    static constexpr int CardHeight   = 256;
    static constexpr int PosterWidth  = 140;
    static constexpr int PosterHeight = 200;

signals:
    void renameRequested();
    void deleteRequested();
    void changed();

    void openStateChanged(FolderCardWidget *folder, bool open);
    void openWaveFinished();

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QString m_name;
    QString m_uid;
    QList<AnimeCardWidget*> m_cards;
    bool m_open = false;

    // Защита от «дребезга»: при частых кликах каскады анимаций
    // накладываются друг на друга, и карточки не успевают за папкой
    int            m_openGeneration = 0;
    QElapsedTimer  m_openTimer;

    bool m_clickActive = false;
    bool m_highlighted = false;

    QPoint m_dragStartPos;
    QPoint m_pressPos;

    QLabel *m_shikimoriBadge = nullptr;
    QLabel *m_posterLabel    = nullptr;
    QLabel *m_countBadge     = nullptr;
    QLabel *m_scoreBadge     = nullptr;
    QLabel *m_titleLabel     = nullptr;

    void updateStyle();

    // Последовательные анимации раскрытия/закрытия:
    // карточка выезжает на своё место из-за предыдущей, соседи
    // сдвигаются по одной — без «пустых» скачков
    void startOpenSequence();
    void startCloseSequence();
    void finishCloseSequence();
    void resetCardsForWave();
    void stopSequence();
    void ensureSeqTimer(int interval);
    void stepOpenWave();
    void finishOpenWave();

    QList<QPointer<AnimeCardWidget>> m_seqCards;
    QList<QPoint> m_seqFinal;
    int     m_seqIndex = 0;
    bool    m_seqOpening = true;
    QTimer *m_seqTimer = nullptr;

    void relayoutBody();
    void reconcileCardState();
    void updateBackdropGeometry();
    void setBackdropVisible(bool visible);
    void updateCategoryBackground();

    bool m_waveActive = false;
    // Пользователь попросил открыть папку, пока доигрывало закрытие
    bool m_pendingOpen = false;
    bool m_pendingStartupWave = false;
    qreal m_backdropAlpha = 0.0;
    QTimer *m_backdropFade = nullptr;
    QTimer  *m_stateTimer = nullptr;
    qreal m_backdropFrom = 0.0;
    qreal m_backdropTarget = 0.0;
    int   m_backdropDuration = 1;
    QTimer *m_backdropTimer = nullptr;
    QElapsedTimer m_backdropClock;
    QEasingCurve m_backdropEasing = QEasingCurve(QEasingCurve::OutQuart);
    void insertCardIntoLayout(AnimeCardWidget *card);

    // Приводит карточки к финальному состоянию без анимации
    void applyCardVisibility(bool visible);

    // Останавливает все идущие анимации карточек
    void cancelCardAnimations();

};

#endif // FOLDERCARDWIDGET_H

