#include "postereditor.h"

#include "animecardwidget.h"
#include "collectionstore.h"
#include "theme.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <memory>
#include <functional>

#include <QContextMenuEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QImageReader>
#include <QMessageBox>
#include <QStringList>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QUrl>

PosterEditor::PosterEditor(QNetworkAccessManager *network, QWidget *parent)
    : QWidget(parent)
    , m_network(network)
{
    setMinimumSize(SlotWidth, SlotHeight);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
}

void PosterEditor::setCard(AnimeCardWidget *card)
{
    m_card = card;
    m_offset = QPointF(0, 0);
    m_zoom = 1.0;
    m_fitWhole = false;
    m_changed = false;
    m_source = QImage();

    if (!card)
    {
        update();
        return;
    }

    // Сначала оригинал, если нет — миниатюра
    QString path = card->posterPath();

    if (path.isEmpty() || !QFile::exists(path))
    {
        if (card->shikimoriId() > 0)
        {
            const QString thumb =
                CollectionStore::thumbFilePath(card->shikimoriId());

            if (QFile::exists(thumb))
                path = thumb;
        }
    }

    if (!path.isEmpty())
    {
        QImageReader reader(path);
        reader.setAutoTransform(true);

        QImage image = reader.read();

        // Очень большие файлы уменьшаем заранее: качество на экране то же,
        // а память и скорость лучше
        const int limit = qMax(PosterEditor::SlotWidth,
                               PosterEditor::SlotHeight) * 2;

        if (!image.isNull()
            && qMax(image.width(), image.height()) > limit)
        {
            image = image.scaled(limit, limit,
                                 Qt::KeepAspectRatio,
                                 Qt::SmoothTransformation);
        }

        if (!image.isNull())
            m_source = image;
    }

    update();
}

void PosterEditor::setEditing(bool editing)
{
    m_editing = editing;

    if (!editing)
    {
        m_dragging = false;
        m_hovered = false;
    }

    setCursor(editing ? Qt::OpenHandCursor : Qt::ArrowCursor);
    update();
}

// ------------------------------------------------------------
// Геометрия
// ------------------------------------------------------------

QSizeF PosterEditor::scaledSize(const QSizeF &slot) const
{
    if (m_source.isNull())
        return QSizeF(0, 0);

    const QSizeF src(m_source.width(), m_source.height());

    if (m_fitWhole)
    {
        const qreal k = qMin(slot.width() / src.width(),
                             slot.height() / src.height()) * m_zoom;

        return QSizeF(src.width() * k, src.height() * k);
    }

    // «Заполнить»: масштаб по большей стороне, края обрезаются
    const qreal k = qMax(slot.width() / src.width(),
                         slot.height() / src.height()) * m_zoom;

    return QSizeF(src.width() * k, src.height() * k);
}

void PosterEditor::clampOffset()
{
    if (m_source.isNull())
    {
        m_offset = QPointF(0, 0);
        return;
    }

    const QSizeF slot(width(), height());
    const QSizeF scaled = scaledSize(slot);

    // Насколько можно увести картинку, чтобы не было пустых краёв
    const qreal maxX = qMax<qreal>(0.0, (scaled.width() - slot.width()) / 2.0);
    const qreal maxY = qMax<qreal>(0.0, (scaled.height() - slot.height()) / 2.0);

    m_offset.setX(qBound(-maxX, m_offset.x(), maxX));
    m_offset.setY(qBound(-maxY, m_offset.y(), maxY));
}

// ------------------------------------------------------------
// Отрисовка
// ------------------------------------------------------------

QRect PosterEditor::resetButtonRect() const
{
    return QRect(8, 8, 26, 26);
}

void PosterEditor::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF slot(0, 0, width(), height());

    QPainterPath clip;
    clip.addRoundedRect(slot, Theme::Size::RadiusLarge,
                        Theme::Size::RadiusLarge);

    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setClipPath(clip);

    // Серый фон — он виден там, где картинка не покрывает слот
    painter.fillRect(slot, QColor(52, 52, 58));

    if (!m_source.isNull())
    {
        const QSizeF scaled = scaledSize(slot.size());

        QRectF target(slot.center().x() - scaled.width() / 2.0 + m_offset.x(),
                      slot.center().y() - scaled.height() / 2.0 + m_offset.y(),
                      scaled.width(), scaled.height());

        painter.drawImage(target, m_source);
    }
    else
    {
        painter.setPen(QColor(150, 150, 160));
        painter.drawText(slot, Qt::AlignCenter, QStringLiteral("нет постера"));
    }

    painter.restore();

    // ---------- Режим правки ----------
    if (m_editing)
    {
        // Голубая подсветка: рамка + лёгкая заливка
        painter.setPen(QPen(QColor(Theme::Color::AccentBlue()), 2));
        QColor soft(Theme::Color::AccentBlueSoft());
        soft.setAlpha(m_hovered ? 60 : 28);
        painter.setBrush(soft);
        painter.drawRoundedRect(slot.adjusted(1, 1, -1, -1),
                                Theme::Size::RadiusLarge,
                                Theme::Size::RadiusLarge);

        // ---------- Кнопка сброса в левом верхнем углу ----------
        const QRect resetRect = resetButtonRect();

        painter.setPen(Qt::NoPen);
        painter.setBrush(m_resetHovered ? QColor(255, 255, 255, 60)
                                        : QColor(0, 0, 0, 120));
        painter.drawRoundedRect(resetRect, 6, 6);

        painter.setPen(QPen(QColor(235, 235, 240), 2));

        QPainterPath arrow;
        const QPointF c = resetRect.center();
        const qreal r = 7.0;

        arrow.addEllipse(c, r, r);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(arrow);

        // Стрелка «сброса»
        painter.drawLine(QPointF(c.x() - r, c.y()),
                         QPointF(c.x() - r + 5, c.y()));
        painter.drawLine(QPointF(c.x() - r, c.y()),
                         QPointF(c.x() - r + 3, c.y() - 3));
        painter.drawLine(QPointF(c.x() - r, c.y()),
                         QPointF(c.x() - r + 3, c.y() + 3));
    }
}

// ------------------------------------------------------------
// Мышь
// ------------------------------------------------------------

void PosterEditor::mousePressEvent(QMouseEvent *event)
{
    if (!m_editing)
    {
        QWidget::mousePressEvent(event);
        return;
    }

    if (event->button() == Qt::LeftButton)
    {
        // Кнопка сброса?
        if (resetButtonRect().contains(event->pos()))
        {
            resetToShikimori();
            return;
        }

        m_dragging = true;
        m_moved = false;
        m_pressPos = event->pos();
        m_pressOffset = m_offset;

        setCursor(Qt::ClosedHandCursor);
    }
}

void PosterEditor::mouseMoveEvent(QMouseEvent *event)
{
    if (m_editing)
    {
        const bool overReset = resetButtonRect().contains(event->pos());

        if (overReset != m_resetHovered)
        {
            m_resetHovered = overReset;
            update();
        }

        if (!m_hovered)
        {
            m_hovered = true;
            update();
        }
    }

    if (m_dragging)
    {
        const QPoint delta = event->pos() - m_pressPos;

        if (delta.manhattanLength() > 3)
            m_moved = true;

        if (m_moved)
        {
            m_offset = m_pressOffset + QPointF(delta);
            clampOffset();
            update();
        }
    }

    QWidget::mouseMoveEvent(event);
}

void PosterEditor::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_dragging)
    {
        m_dragging = false;

        setCursor(m_editing ? Qt::OpenHandCursor : Qt::ArrowCursor);

        // Клик без перетаскивания — выбор файла
        if (!m_moved)
            loadImageFromFile();

        return;
    }

    QWidget::mouseReleaseEvent(event);
}

void PosterEditor::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void PosterEditor::leaveEvent(QEvent *event)
{
    m_hovered = false;
    m_resetHovered = false;
    update();
    QWidget::leaveEvent(event);
}

void PosterEditor::wheelEvent(QWheelEvent *event)
{
    if (!m_editing || m_source.isNull())
    {
        QWidget::wheelEvent(event);
        return;
    }

    const int steps = event->angleDelta().y();

    if (steps == 0)
        return;

    const qreal oldZoom = m_zoom;

    // Шаг приблизительно 10% на «щелчок» колеса
    const qreal factor = (steps > 0) ? 1.10 : (1.0 / 1.10);

    m_zoom = qBound(1.0, m_zoom * factor, 4.0);

    if (!qFuzzyCompare(m_zoom, oldZoom))
    {
        clampOffset();
        update();
        m_changed = true;
        emit posterChanged();
    }

    event->accept();
}

void PosterEditor::contextMenuEvent(QContextMenuEvent *event)
{
    if (!m_editing)
    {
        QWidget::contextMenuEvent(event);
        return;
    }

    QMenu menu(this);

    QAction *centerAction    = menu.addAction("Центрировать");
    QAction *fillAction      = menu.addAction("Заполнить (обрезать края)");
    QAction *fitAction       = menu.addAction("Вписать целиком (с полями)");
    menu.addSeparator();
    QAction *chooseAction    = menu.addAction("Выбрать файл...");
    QAction *resetAction     = menu.addAction("Вернуть постер с Shikimori");

    fillAction->setCheckable(true);
    fitAction->setCheckable(true);
    fillAction->setChecked(!m_fitWhole);
    fitAction->setChecked(m_fitWhole);

    QAction *chosen = menu.exec(event->globalPos());

    if (!chosen)
        return;

    if (chosen == centerAction)
    {
        m_offset = QPointF(0, 0);
        update();
        emit posterChanged();
        m_changed = true;
    }
    else if (chosen == fillAction)
    {
        m_fitWhole = false;
        m_offset = QPointF(0, 0);
        clampOffset();
        update();
        m_changed = true;
        emit posterChanged();
    }
    else if (chosen == fitAction)
    {
        m_fitWhole = true;
        m_offset = QPointF(0, 0);
        update();
        m_changed = true;
        emit posterChanged();
    }
    else if (chosen == chooseAction)
    {
        loadImageFromFile();
    }
    else if (chosen == resetAction)
    {
        resetToShikimori();
    }
}

// ------------------------------------------------------------
// Загрузка картинки
// ------------------------------------------------------------

void PosterEditor::loadImageFromFile()
{
    // Форматы берём у Qt — так в списке будут и webp, и всё остальное,
    // что умеет текущая сборка
    QStringList patterns;

    for (const QByteArray &format : QImageReader::supportedImageFormats())
        patterns << QString("*.") + QString::fromLatin1(format).toLower();

    QString filter = QStringLiteral("Изображения (%1)")
                         .arg(patterns.join(' '));

    filter += QStringLiteral(";;Все файлы (*)");

    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Выберите постер"), QString(), filter);

    if (path.isEmpty())
        return;

    QImageReader reader(path);
    reader.setAutoTransform(true);

    QImage image = reader.read();

    if (image.isNull())
    {
        const QString suffix = QFileInfo(path).suffix().toLower();

        QString hint;

        if (suffix == "webp")
        {
            hint = QStringLiteral(
                "\n\nВ этой сборке Qt нет поддержки WebP. Её даёт дополнительный\n"
                "модуль «Qt Image Formats» — его можно доустановить через\n"
                "Qt Maintenance Tool, и WebP заработает без обновления приложения.");
        }

        QMessageBox::warning(
            this, QStringLiteral("Не удалось открыть файл"),
            QStringLiteral("Формат файла не поддерживается или файл повреждён.\n\n%1%2")
                .arg(reader.errorString(), hint));

        return;
    }

    setSourceImage(image, true);
}

void PosterEditor::setSourceImage(const QImage &image, bool markChanged)
{
    m_source = image;
    m_fitWhole = false;
    m_offset = QPointF(0, 0);
    m_zoom = 1.0;

    clampOffset();
    update();

    if (markChanged)
    {
        m_changed = true;
        emit posterChanged();
    }
}

// ------------------------------------------------------------
// Сброс к постеру с Shikimori
// ------------------------------------------------------------

void PosterEditor::resetToShikimori()
{
    if (!m_card || m_card->shikimoriId() <= 0 || !m_network)
    {
        emit resetFinished(false);
        return;
    }

    downloadPosterFromShikimori();
}

void PosterEditor::downloadPosterFromShikimori()
{
    const int id = m_card ? m_card->shikimoriId() : 0;

    if (id <= 0)
    {
        QMessageBox::information(
            this, QStringLiteral("Постер с Shikimori"),
            QStringLiteral("У этой карточки нет id Shikimori — "
                           "постер можно выбрать только файлом."));
        emit resetFinished(false);
        return;
    }

    if (!m_network)
    {
        emit resetFinished(false);
        return;
    }

    // Старые прямые ссылки Shikimori больше не работают: адрес постера
    // содержит хэш и лежит в /uploads/poster/... Поэтому сначала
    // спрашиваем ссылку у GraphQL, а уже потом качаем картинку
    // id — число, поэтому подставляем его прямо в запрос:
    // переменные в GraphQL нужно ещё объявлять, а так проще и надёжнее
    QJsonObject body;
    body["query"] =
        QString("{ animes(ids: \"%1\") { poster { originalUrl mainUrl } } }")
            .arg(id);

    QNetworkRequest request((QUrl("https://shikimori.io/api/graphql")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("anilection/1.0"));

    QNetworkReply *query = m_network->post(
        request, QJsonDocument(body).toJson(QJsonDocument::Compact));

    connect(query, &QNetworkReply::finished, this, [this, query, id]() {
        query->deleteLater();

        QString posterUrl;

        if (query->error() == QNetworkReply::NoError)
        {
            const QJsonObject root =
                QJsonDocument::fromJson(query->readAll()).object();

            const QJsonArray animes =
                root.value("data").toObject().value("animes").toArray();

            if (!animes.isEmpty())
            {
                const QJsonObject poster =
                    animes.first().toObject().value("poster").toObject();

                posterUrl = poster.value("originalUrl").toString();

                if (posterUrl.isEmpty())
                    posterUrl = poster.value("mainUrl").toString();
            }
        }

        if (posterUrl.isEmpty())
        {
            QMessageBox::warning(
                this, QStringLiteral("Постер с Shikimori"),
                QStringLiteral("Не удалось получить адрес постера "
                               "у Shikimori для этого аниме."));
            emit resetFinished(false);
            return;
        }

        QNetworkRequest imageRequest((QUrl(posterUrl)));
        imageRequest.setHeader(QNetworkRequest::UserAgentHeader,
                               QStringLiteral("anilection/1.0"));

        QNetworkReply *image = m_network->get(imageRequest);

        connect(image, &QNetworkReply::finished, this,
                [this, image, id]() {
            image->deleteLater();

            if (image->error() != QNetworkReply::NoError)
            {
                QMessageBox::warning(
                    this, QStringLiteral("Постер с Shikimori"),
                    QStringLiteral("Не удалось скачать постер.\n\n%1")
                        .arg(image->errorString()));
                emit resetFinished(false);
                return;
            }

            const QByteArray data = image->readAll();
            QImage loaded = QImage::fromData(data);

            if (loaded.isNull())
            {
                QMessageBox::warning(
                    this, QStringLiteral("Постер с Shikimori"),
                    QStringLiteral("Shikimori вернул файл, который не удалось "
                                   "прочитать как картинку."));
                emit resetFinished(false);
                return;
            }

            CollectionStore::removePosterFiles(id);
            CollectionStore::savePosterAndThumb(data, loaded, id);

            setSourceImage(loaded, true);
            emit resetFinished(true);
        });
    });
}

// ------------------------------------------------------------
// Результат
// ------------------------------------------------------------

QImage PosterEditor::resultImage() const
{
    const QSizeF slot(SlotWidth, SlotHeight);

    if (m_source.isNull())
    {
        QImage empty(SlotWidth * 2, SlotHeight * 2,
                     QImage::Format_ARGB32_Premultiplied);
        empty.fill(QColor(52, 52, 58));
        return empty;
    }

    // Масштаб результата: стараемся НЕ терять детали исходной картинки.
    // Раньше всегда рендерили в 2x от слота: у больших постеров это
    // давало мягкую/лесенчатую картинку после сохранения.
    qreal scale = qMax(slot.width() / m_source.width(),
                       slot.height() / m_source.height());

    // Не меньше 1x слота и не больше 3x — чтобы файл не разросся
    const qreal pixels = qBound<qreal>(1.0, scale * 2.0, 3.0);

    const int outWidth  = qRound(slot.width() * pixels);
    const int outHeight = qRound(slot.height() * pixels);

    QImage result(outWidth, outHeight, QImage::Format_ARGB32_Premultiplied);
    result.fill(QColor(52, 52, 58));

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QSizeF bigSlot(outWidth, outHeight);
    const QSizeF scaled = scaledSize(bigSlot);

    QRectF target(bigSlot.width() / 2.0 - scaled.width() / 2.0
                      + m_offset.x() * pixels,
                  bigSlot.height() / 2.0 - scaled.height() / 2.0
                      + m_offset.y() * pixels,
                  scaled.width(), scaled.height());

    painter.drawImage(target, m_source);
    painter.end();

    return result;
}

QPixmap PosterEditor::resultPixmap() const
{
    return QPixmap::fromImage(resultImage().scaled(
        SlotWidth, SlotHeight,
        Qt::KeepAspectRatioByExpanding,
        Qt::SmoothTransformation));
}
