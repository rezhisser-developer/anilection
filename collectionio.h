#ifndef COLLECTIONIO_H
#define COLLECTIONIO_H

#include <QList>
#include <QJsonObject>
#include <QString>

// ============================================================
// Обмен коллекцией с другими приложениями
// ============================================================
//
// Одна запись — общее представление для всех форматов.
// Статус хранится в «наших» ключах:
//   watching / completed / planned / on_hold / dropped
// (пустая строка — статус неизвестен).

struct CollectionItem
{
    int     shikimoriId   = 0;
    QString originalName;
    QString russianName;
    int     episodes      = 0;
    int     airedEpisodes = 0;
    double  shikimoriScore = 0.0;
    double  personalScore  = 0.0;
    QString status;
};

namespace CollectionIO
{

// ---------- Экспорт ----------
bool exportMalXml(const QString &filePath,
                  const QList<CollectionItem> &items);

// Таблица для Excel и прочих таблиц. Разделитель — «;»,
// чтобы русский Excel открывал файл по столбцам без мастера импорта.
bool exportCsv(const QString &filePath,
               const QList<CollectionItem> &items);

// Резервная копия anilection — тот же JSON, что и collection.json
bool exportNativeJson(const QString &filePath,
                      const QJsonObject &root);

// ---------- Импорт ----------
bool importMalXml(const QString &filePath,
                  QList<CollectionItem> *items,
                  QString *error);

bool importCsv(const QString &filePath,
               QList<CollectionItem> *items,
               QString *error);

bool importNativeJson(const QString &filePath,
                      QJsonObject *root,
                      QString *error);

} // namespace CollectionIO

#endif // COLLECTIONIO_H
