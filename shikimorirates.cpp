#include "shikimorirates.h"

#include <QJsonObject>
#include <QJsonValue>

namespace
{

// В ответах Shikimori часть полей приходит то числом, то строкой
double toDouble(const QJsonValue &value)
{
    if (value.isDouble())
        return value.toDouble();

    if (value.isString())
        return value.toString().toDouble();

    return 0.0;
}

int toInt(const QJsonValue &value)
{
    if (value.isDouble())
        return value.toInt();

    if (value.isString())
        return value.toString().toInt();

    return 0;
}

QString posterUrl(const QJsonObject &anime)
{
    const QJsonObject poster = anime.value("poster").toObject();

    QString url = poster.value("originalUrl").toString();

    if (url.isEmpty())
        url = poster.value("mainUrl").toString();

    // Относительные ссылки встречаются в старых ответах API
    if (url.startsWith(QLatin1Char('/')))
        url.prepend(QStringLiteral("https://shikimori.io"));

    return url;
}

} // namespace

namespace ShikimoriRates
{

QHash<int, ShikimoriRate> parse(const QJsonArray &rates)
{
    QHash<int, ShikimoriRate> result;

    for (const QJsonValue &value : rates)
    {
        if (!value.isObject())
            continue;

        const QJsonObject rate  = value.toObject();
        const QJsonObject anime = rate.value("anime").toObject();

        ShikimoriRate parsed;

        parsed.animeId = toInt(anime.value("id"));

        if (parsed.animeId <= 0)
            continue;

        parsed.name            = anime.value("name").toString();
        parsed.russianName     = anime.value("russian").toString();
        parsed.episodes        = toInt(anime.value("episodes"));
        parsed.shikimoriScore  = toDouble(anime.value("score"));
        parsed.personalScore   = toDouble(rate.value("score"));
        parsed.watchedEpisodes = toInt(rate.value("episodes"));
        parsed.status          = rate.value("status").toString();
    parsed.createdAt       = rate.value("createdAt").toString();
    parsed.updatedAt       = rate.value("updatedAt").toString();
        parsed.posterUrl       = posterUrl(anime);

        result.insert(parsed.animeId, parsed);
    }

    return result;
}

QString listNameForStatus(const QString &status)
{
    if (status == QLatin1String("watching")
        || status == QLatin1String("rewatching"))
    {
        return QStringLiteral("Смотрю");
    }

    if (status == QLatin1String("completed"))
        return QStringLiteral("Просмотрено");

    if (status == QLatin1String("planned"))
        return QStringLiteral("Планирую");

    if (status == QLatin1String("on_hold"))
        return QStringLiteral("Отложено");

    if (status == QLatin1String("dropped"))
        return QStringLiteral("Брошено");

    return QString();
}

} // namespace ShikimoriRates
