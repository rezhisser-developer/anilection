#ifndef ANIMEDETAILSDIALOG_H
#define ANIMEDETAILSDIALOG_H

#include <QDialog>

class AnimeCardWidget;
class QLabel;
class PosterEditor;
class QWidget;
class QVBoxLayout;
class QProgressBar;
class QSpinBox;
class QDateEdit;
class QDoubleSpinBox;
class QPushButton;
class QNetworkAccessManager;
class QNetworkReply;
class QMouseEvent;
class QKeyEvent;
struct ShikimoriAnimeInfo;

// ============================================================
// Большая карточка аниме
// ============================================================
//
// Открывается двойным кликом по карточке: по центру постер и
// информация, вокруг — затемнение. Клик по затемнению, крестик
// и Escape закрывают окно.
//
// Жанры, студии, темы и связанные аниме подгружаются с Shikimori
// уже после открытия окна, чтобы оно появлялось мгновенно.

class AnimeDetailsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AnimeDetailsDialog(AnimeCardWidget *card,
                                QNetworkAccessManager *network,
                                QWidget *parent = nullptr,
                                bool editMode = false);

signals:
    // Значения карточки поменяли — коллекцию нужно сохранить
    void cardChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    AnimeCardWidget       *m_card    = nullptr;
    QWidget               *m_panel   = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QLabel                *m_statusLabel  = nullptr;
    QVBoxLayout           *m_detailsLayout = nullptr;

    // Название на русском (клик раскрывает оригинальное) и его пара
    PosterEditor *m_posterEditor = nullptr;   // постер с редактором
    QLabel       *m_posterHint   = nullptr;   // подсказка о размере

    QLabel *m_titleLabel    = nullptr;
    QLabel *m_originalLabel = nullptr;
    QLabel *m_factsLabel    = nullptr;
    QString m_titleBase;
    bool    m_originalShown = false;

    void buildUi();

    // ---------- Оригинальное название ----------
    void setOriginalShown(bool shown);
    void updateTitleText();

    // ---------- Редактирование прямо в карточке ----------
    QLabel         *m_watchedLabel  = nullptr;
QLabel         *m_episodesCount = nullptr;  // «13/13» справа от полоски   // «Просмотрено 16 из 16»
    QSpinBox       *m_watchedSpin   = nullptr;   // редактор просмотренных
    QLabel         *m_watchedSuffix = nullptr;   // «из 16»
    QLabel         *m_watchedDateLabel = nullptr; // «Дата просмотра: …»
    QDateEdit      *m_watchedDateEdit  = nullptr; // редактор даты
    bool            m_watchedDateCleared = false; // дату убрали вручную
    QLabel         *m_personalChip  = nullptr;   // «Моя ★ 8.5»
    QDoubleSpinBox *m_scoreSpin     = nullptr;   // редактор личной оценки
    QProgressBar   *m_progress      = nullptr;

    QPushButton *m_editButton   = nullptr;
    QPushButton *m_saveButton   = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QPushButton *m_openButton   = nullptr;

    bool m_editMode = false;

    void setEditMode(bool edit);
    void savePosterIfChanged();
    void updateView();
    void applyChanges();

    // ---------- Информация с Shikimori ----------
    void fetchInfo();
    void onInfoLoaded(QNetworkReply *reply);
    void fillDetails(const ShikimoriAnimeInfo &info);

    QPixmap posterPixmap(int maxWidth, int maxHeight) const;
};

#endif // ANIMEDETAILSDIALOG_H
