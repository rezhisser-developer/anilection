#ifndef COLLECTIONSTORE_H
#define COLLECTIONSTORE_H

#include <QByteArray>
#include <QImage>
#include <QPixmap>
#include <QString>

class QNetworkAccessManager;

// ============================================================
// Хранение коллекции: пути к данным и кэш постеров
// ============================================================
//
// Всё, что знает, где лежат файлы приложения, и умеет их
// читать/писать вне виджетов. UI-слой вызывает эти функции.

namespace CollectionStore
{

// ---------- Пути ----------
// Папка данных: настройка из параметров, иначе AppData
QString dataDir();

QString collectionFilePath();
QString postersDir();
QString thumbsDir();

// Путь к существующему файлу постера (оригинала) любого формата.
// Если файла ещё нет — путь, по которому он будет сохранён.
QString posterFilePath(int shikimoriId);

// То же для миниатюры, которую показывает сетка карточек
QString thumbFilePath(int shikimoriId);

// Путь для JSON: внутри папки данных — относительный
QString portablePosterPath(const QString &path);

// ---------- Постеры ----------
// Оригинал сохраняется БЕЗ перекодирования (JPEG остаётся JPEG,
// PNG остаётся PNG), поэтому качество не теряется и файл не растёт.
// Рядом делается миниатюра для сетки. Возвращает путь к оригиналу.
QString savePosterAndThumb(const QByteArray &originalData,
                           const QImage &image,
                           int shikimoriId);

// Только миниатюра (когда оригинал уже лежит в кэше)
void saveThumbnail(const QImage &image, int shikimoriId);

// Удаляет из кэша постер и миниатюру (все форматы) — нужно для
// перекачивания картинок в исходном качестве
void removePosterFiles(int shikimoriId);

// Берёт постер из кэша, иначе скачивает (синхронно, с прокачкой
// событий). Пустой QPixmap — если скачать не вышло.
// savedPath (необязательный) получает путь к файлу в кэше.
QPixmap loadOrDownloadPoster(QNetworkAccessManager *manager,
                             int shikimoriId,
                             const QString &posterUrl,
                             QString *savedPath = nullptr);

} // namespace CollectionStore

#endif // COLLECTIONSTORE_H
