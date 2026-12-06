#ifndef POSTEREDITOR_H
#define POSTEREDITOR_H

#include <QWidget>
#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QPointF>

class AnimeCardWidget;
class QNetworkAccessManager;
class QTimer;
class QWheelEvent;

// Редактор постера карточки.
//
// В обычном режиме просто показывает постер. В режиме правки:
//   • постер подсвечивается голубым, клик — выбор файла;
//   • картинка «заполняет» слот с обрезкой краёв, её можно двигать мышью,
//     чтобы выбрать видимую часть;
//   • правая кнопка — меню: центрировать / вписать целиком / заполнить;
//   • маленькая картинка дополняется серым фоном до размера слота;
//   • кнопка в левом верхнем углу — сбросить постер на исходный с Shikimori.
class PosterEditor : public QWidget
{
    Q_OBJECT

public:
    explicit PosterEditor(QNetworkAccessManager *network,
                          QWidget *parent = nullptr);

    // Слот постера в «логических» пикселях
    static constexpr int SlotWidth  = 760;
    static constexpr int SlotHeight = 1080;

    void setCard(AnimeCardWidget *card);
    void setEditing(bool editing);
    bool hasChanges() const { return m_changed; }

    // Готовое изображение постер-слота (для сохранения)
    QImage resultImage() const;
    QPixmap resultPixmap() const;

    // Сброс к постеру с Shikimori (сразу, без диалога)
    void resetToShikimori();

signals:
    void posterChanged();
    void resetFinished(bool ok);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void loadImageFromFile();
    void setSourceImage(const QImage &image, bool markChanged);
    void clampOffset();
    QSizeF  scaledSize(const QSizeF &slot) const;
    QRect  resetButtonRect() const;
    void downloadPosterFromShikimori();

    AnimeCardWidget *m_card = nullptr;
    QNetworkAccessManager *m_network = nullptr;

    QImage    m_source;          // исходная картинка
    QPointF   m_offset;          // смещение картинки внутри слота
    qreal     m_zoom = 1.0;      // приближение (колесо мыши)
    bool      m_fitWhole = false; // вписать целиком (серые поля)
    bool      m_editing  = false;
    bool      m_changed  = false;
    bool      m_hovered  = false;
    bool      m_resetHovered = false;

    bool      m_dragging = false;
    bool      m_moved = false;
    QPoint    m_pressPos;
    QPointF   m_pressOffset;
};

#endif // POSTEREDITOR_H
