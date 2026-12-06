#include "collectionstore.h"

#include <QBuffer>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

namespace
{

// Форматы, в которых может прийти постер с Shikimori.
// Порядок — приоритет поиска существующего файла.
const QStringList &imageExtensions()
{
    static const QStringList extensions {
        QStringLiteral("png"),
        QStringLiteral("jpg"),
        QStringLiteral("jpeg"),
        QStringLiteral("webp"),
        QStringLiteral("gif"),
        QStringLiteral("bmp")
    };

    return extensions;
}

// Формат по «магическим» байтам: расширение из URL бывает врёт,
// а вот содержимое — никогда
QString formatFromData(const QByteArray &data)
{
    if (data.startsWith("\x89PNG"))
        return QStringLiteral("png");

    if (data.startsWith("\xFF\xD8\xFF"))
        return QStringLiteral("jpg");

    if (data.startsWith("GIF8"))
        return QStringLiteral("gif");

    if (data.startsWith("BM"))
        return QStringLiteral("bmp");

    if (data.size() > 12
        && data.startsWith("RIFF")
        && data.mid(8, 4) == "WEBP")
    {
        return QStringLiteral("webp");
    }

    return QString();
}

// Существующий файл с любым поддерживаемым расширением либо
// путь по умолчанию (для сохранения нового файла)
QString imagePath(const QString &dir, int shikimoriId,
                  const QString &defaultExtension)
{
    const QString base = QDir(dir).filePath(QString::number(shikimoriId));

    for (const QString &extension : imageExtensions())
    {
        const QString candidate = base + "." + extension;

        if (QFile::exists(candidate))
            return candidate;
    }

    return base + "." + defaultExtension;
}

// Удаляем старый файл, если формат сменился (был .png, стал .jpg)
void removeOtherFormats(const QString &dir, int shikimoriId,
                        const QString &keepExtension)
{
    const QString base = QDir(dir).filePath(QString::number(shikimoriId));

    for (const QString &extension : imageExtensions())
    {
        if (extension == keepExtension)
            continue;

        QFile::remove(base + "." + extension);
    }
}

} // namespace

namespace CollectionStore
{

// ============================================================
// Пути
// ============================================================
QString dataDir()
{
    QSettings settings;
    QString customPath = settings.value("settings/customDataDir").toString();

    if (!customPath.isEmpty() && QDir(customPath).exists()) {
        return customPath;
    }

    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString collectionFilePath()
{
    return QDir(dataDir()).filePath("collection.json");
}

QString postersDir()
{
    return QDir(dataDir()).filePath("posters");
}

QString thumbsDir()
{
    return QDir(dataDir()).filePath("thumbs");
}

QString posterFilePath(int shikimoriId)
{
    return imagePath(postersDir(), shikimoriId, QStringLiteral("png"));
}

QString thumbFilePath(int shikimoriId)
{
    return imagePath(thumbsDir(), shikimoriId, QStringLiteral("png"));
}

QString portablePosterPath(const QString &path)
{
    if (path.isEmpty())
        return path;

    const QString rel = QDir(dataDir()).relativeFilePath(path);

    // Постер лежит вне папки данных (например, остался в старой
    // папке после её смены) — такой путь оставляем абсолютным
    if (rel.startsWith("../") || rel.startsWith("..\\"))
        return path;

    return rel;
}
// ============================================================
// Постеры
// ============================================================

QString savePosterAndThumb(const QByteArray &originalData,
                           const QImage &image,
                           int shikimoriId)
{
    if (image.isNull() || shikimoriId <= 0)
        return QString();

    // ---------- Оригинал ----------
    QString extension = formatFromData(originalData);
    QByteArray data   = originalData;

    if (extension.isEmpty())
    {
        // Исходных байт нет или формат незнакомый — пишем PNG
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);

        if (!image.save(&buffer, "PNG"))
            return QString();

        extension = QStringLiteral("png");
    }

    const QDir dir(postersDir());

    if (!dir.exists())
        dir.mkpath(".");

    const QString path =
        dir.filePath(QString::number(shikimoriId) + "." + extension);

    QSaveFile file(path);

    if (file.open(QIODevice::WriteOnly))
    {
        file.write(data);

        if (!file.commit())
            qWarning() << "Не удалось сохранить постер" << path;
    }
    else
    {
        qWarning() << "Не удалось открыть постер на запись" << path;
        return path;
    }

    // Старый файл другого формата больше не нужен
    removeOtherFormats(postersDir(), shikimoriId, extension);

    saveThumbnail(image, shikimoriId);

    return path;
}

void saveThumbnail(const QImage &image, int shikimoriId)
{
    if (image.isNull() || shikimoriId <= 0)
        return;

    // 2× от размера карточки: хватает и для экранов с высокой плотностью
    const QImage thumb = image.scaled(
        280, 400,
        Qt::KeepAspectRatioByExpanding,
        Qt::SmoothTransformation
        );

    const QDir dir(thumbsDir());

    if (!dir.exists())
        dir.mkpath(".");

    // JPEG не умеет прозрачность — такие картинки оставляем в PNG
    const bool hasAlpha = thumb.hasAlphaChannel();

    const QString extension = hasAlpha ? QStringLiteral("png")
                                       : QStringLiteral("jpg");

    const QString path =
        dir.filePath(QString::number(shikimoriId) + "." + extension);

    const bool saved = hasAlpha ? thumb.save(path, "PNG")
                                : thumb.save(path, "JPEG", 95);

    if (!saved)
    {
        qWarning() << "Не удалось сохранить миниатюру" << path;
        return;
    }

    removeOtherFormats(thumbsDir(), shikimoriId, extension);
}

void removePosterFiles(int shikimoriId)
{
    if (shikimoriId <= 0)
        return;

    const QString posters = postersDir();
    const QString thumbs  = thumbsDir();

    for (const QString &extension : imageExtensions())
    {
        QFile::remove(posters + "/" + QString::number(shikimoriId)
                      + "." + extension);
        QFile::remove(thumbs + "/" + QString::number(shikimoriId)
                      + "." + extension);
    }
}

// ============================================================
// Постер: берём из кэша, иначе качаем
// ============================================================
QPixmap loadOrDownloadPoster(QNetworkAccessManager *manager,
                             int shikimoriId,
                             const QString &posterUrl,
                             QString *savedPath)
{
    QPixmap poster;

    const QString cached = posterFilePath(shikimoriId);

    if (shikimoriId > 0 && QFile::exists(cached))
    {
        poster.load(cached);

        if (savedPath)
            *savedPath = cached;

        return poster;
    }

    if (savedPath)
        *savedPath = cached;

    if (!manager || posterUrl.isEmpty() || shikimoriId <= 0)
        return poster;

    QNetworkRequest req{QUrl(posterUrl)};
    req.setHeader(
        QNetworkRequest::UserAgentHeader,
        "anilection/1.0"
        );

    QNetworkReply *imgReply = manager->get(req);

    QEventLoop loop;
    QObject::connect(imgReply, &QNetworkReply::finished,
                     &loop, &QEventLoop::quit);
    loop.exec();

    const QByteArray data = imgReply->readAll();
    const bool ok = (imgReply->error() == QNetworkReply::NoError);

    imgReply->deleteLater();

    QImage image;

    if (ok && image.loadFromData(data))
    {
        poster = QPixmap::fromImage(image);

        // Оригинал сохраняем как есть, без перекодирования
        const QString path = savePosterAndThumb(data, image, shikimoriId);

        if (savedPath && !path.isEmpty())
            *savedPath = path;
    }

    return poster;
}

} // namespace CollectionStore
