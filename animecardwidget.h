#ifndef ANIMECARDWIDGET_H
#define ANIMECARDWIDGET_H

#include <QElapsedTimer>
#include <QFrame>
#include <QPixmap>
#include <QPoint>

class QLabel;
class QContextMenuEvent;
class QMouseEvent;
class QTimer;

class AnimeCardWidget : public QFrame
{
    Q_OBJECT

private:
    // Нужно встроенному методу ниже, поэтому объявлено раньше
    bool   m_multiSelected = false;

public:
    explicit AnimeCardWidget(QWidget *parent = nullptr);

    void setData(int shikimoriId,
                 const QPixmap &poster,
                 const QString &name,
                 const QString &russianName,
                 int episodes,
                 int airedEpisodes,
                 double shikimoriScore,
                 double personalScore,
                 const QString &posterPath = QString());

    void setAiredEpisodes(int n);
    void setPersonalScore(double s);
    void setShikimoriScore(double s);

    // Новый постер (из редактора постеров)
    void setPoster(const QPixmap &pixmap, const QString &path);

    // Уникальный id карточки: нужен, чтобы отмена удаляла именно копию,
    // а не оригинал с таким же названием
    void    setUid(const QString &uid) { m_uid = uid; }
    QString uid() const { return m_uid; }

    // Дата просмотра (заполняется при синхронизации, можно править вручную)
    void    setWatchedDate(const QString &date);
    QString watchedDate() const { return m_watchedDate; }

    void setInFolder(bool inFolder);
    bool isInFolder() const { return m_inFolder; }

    void setFolderDropHighlight(bool on);

    // Выделение в режиме множественного выбора (Alt + ЛКМ)
    void setMultiSelected(bool on);

    // Карточка подходит поиску/фильтру — подсвечиваем заметнее
    void setSearchMatch(bool on);
    bool isMultiSelected() const { return m_multiSelected; }

    int     shikimoriId()    const { return m_shikimoriId; }
    QString originalName()   const { return m_originalName; }
    QString russianName()    const { return m_russianName; }
    int     episodes()       const { return m_episodes; }
    int     airedEpisodes()  const { return m_airedEpisodes; }
    double  shikimoriScore() const { return m_shikimoriScore; }
    double  personalScore()  const { return m_personalScore; }
    QString posterPath()     const { return m_posterPath; }

    static constexpr int CardWidth    = 150;
    static constexpr int CardHeight   = 256;
    static constexpr int PosterWidth  = 140;
    static constexpr int PosterHeight = 200;

signals:
    void editRequested();
    void deleteRequested();
    void extractRequested();
    void createFolderRequested(AnimeCardWidget *target,
                               AnimeCardWidget *dragged);

    // Двойной клик по карточке — открыть большую карточку аниме
    void showDetailsRequested();

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    int     m_shikimoriId    = 0;
    QString m_originalName;
    QString m_russianName;
    int     m_episodes       = 0;
    int     m_airedEpisodes  = 0;
    double  m_shikimoriScore = 0.0;
    double  m_personalScore  = 0.0;
    QString m_posterPath;

    bool   m_expanded      = false;
    bool   m_dragStarted   = false;
    QString m_uid;
    QString m_watchedDate;
    bool   m_searchMatch   = false;
    bool   m_inFolder      = false;
    bool   m_dropHighlight = false;
    QPoint m_pressPos;
    QPoint m_dragStartPos;

    // Счётчик кликов: одиночный раскрывает название, двойной
    // открывает большую карточку
    int     m_clickCount = 0;
    QElapsedTimer m_lastSingleClick;   // момент прошлого одиночного клика
    QTimer *m_clickTimer = nullptr;

    QLabel *posterLabel    = nullptr;
    QLabel *scoreBadge     = nullptr;
    QLabel *shikimoriBadge = nullptr;
    QLabel *titleLabel     = nullptr;

    void applyBaseStyle();
    void updateTitle();
    void updateScoreBadge();
    void updateShikimoriBadge();
    void toggleExpanded();
};

#endif // ANIMECARDWIDGET_H