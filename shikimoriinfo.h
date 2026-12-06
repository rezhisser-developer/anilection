#ifndef SHIKIMORIINFO_H
#define SHIKIMORIINFO_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// ============================================================
// Подробная информация об аниме с Shikimori
// ============================================================
//
// Вынесено из интерфейса: разбор ответа GraphQL в одном месте,
// чтобы его можно было тестировать без окон.

struct ShikimoriRelated
{
    QString relationText;   // «Сиквел», «Адаптация», «Другая история»…
    int     animeId = 0;
    QString name;
    QString russianName;
};

struct ShikimoriAnimeInfo
{
    int     id = 0;
    QString kind;        // tv / movie / ova / ona / special / music
    QString rating;      // g / pg / pg_13 / r / r_plus / rx
    QString status;      // released / ongoing / anons
    QString airedOn;     // 2009-04-05
    int     duration = 0;   // минут на серию
    int     episodes = 0;
    double  score    = 0.0;

    QStringList genres;        // kind == genre
    QStringList themes;        // kind == theme
    QStringList demographics;  // kind == demographic
    QStringList studios;

    QList<ShikimoriRelated> related;
    QList<int>             relatedIds;   // только id — для группировки в папки

    // Версия записи кэша: старая запись (0) не содержит связей,
    // поэтому её нужно перезагрузить с Shikimori
    int cacheVersion = 0;

    bool isEmpty() const { return id <= 0; }
};

namespace ShikimoriInfo
{

// Разбор одного аниме из ответа GraphQL
ShikimoriAnimeInfo parse(const QJsonObject &anime);

// Кэш для фильтров: только то, что нужно для отбора
QJsonObject      toJson(const ShikimoriAnimeInfo &info);
ShikimoriAnimeInfo fromJson(const QJsonObject &object);

// Запрос на пачку аниме (до 50 id за раз)
QString batchQuery(const QList<int> &ids);

// Человеческие подписи для кодов Shikimori
QString kindLabel(const QString &kind);
QString statusLabel(const QString &status);
QString ratingLabel(const QString &rating);

// Год из даты «2009-04-05»
QString yearFromAired(const QString &airedOn);

// Дата выхода «2009-04-05» → «05.04.2009» (пусто, если даты нет)
QString formatAiredDate(const QString &airedOn);

} // namespace ShikimoriInfo

#endif // SHIKIMORIINFO_H
