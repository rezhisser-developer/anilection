#include "shikimoriinfo.h"

#include <QJsonArray>
#include <QJsonValue>

namespace
{

int toInt(const QJsonValue &value)
{
    if (value.isDouble())
        return value.toInt();

    if (value.isString())
        return value.toString().toInt();

    return 0;
}

double toDouble(const QJsonValue &value)
{
    if (value.isDouble())
        return value.toDouble();

    if (value.isString())
        return value.toString().toDouble();

    return 0.0;
}

// Русское название, если есть, иначе оригинальное
QString displayName(const QJsonObject &object)
{
    const QString russian = object.value("russian").toString().trimmed();

    if (!russian.isEmpty())
        return russian;

    return object.value("name").toString().trimmed();
}

} // namespace

namespace ShikimoriInfo
{

ShikimoriAnimeInfo parse(const QJsonObject &anime)
{
    ShikimoriAnimeInfo info;

    if (anime.isEmpty())
        return info;

    info.cacheVersion = 2;
    info.id       = toInt(anime.value("id"));
    info.kind     = anime.value("kind").toString();
    info.rating   = anime.value("rating").toString();
    info.status   = anime.value("status").toString();
    info.airedOn  = anime.value("airedOn").toObject().value("date").toString();
    info.duration = toInt(anime.value("duration"));
    info.episodes = toInt(anime.value("episodes"));
    info.score    = toDouble(anime.value("score"));

    // ---------- Жанры, темы, аудитория ----------
    for (const QJsonValue &value : anime.value("genres").toArray())
    {
        if (!value.isObject())
            continue;

        const QJsonObject genre = value.toObject();
        const QString kind = genre.value("kind").toString();

        const QString name = displayName(genre);

        if (name.isEmpty())
            continue;

        if (kind == QLatin1String("theme"))
            info.themes.append(name);
        else if (kind == QLatin1String("demographic"))
            info.demographics.append(name);
        else
            info.genres.append(name);
    }

    // ---------- Студии ----------
    for (const QJsonValue &value : anime.value("studios").toArray())
    {
        if (!value.isObject())
            continue;

        const QString name = value.toObject().value("name").toString().trimmed();

        if (name.isEmpty() || info.studios.contains(name))
            continue;

        info.studios.append(name);
    }

    // ---------- Связанные аниме ----------
    for (const QJsonValue &value : anime.value("related").toArray())
    {
        if (!value.isObject())
            continue;

        const QJsonObject related = value.toObject();

        // Связи с мангой приходят с anime: null — их пропускаем
        if (!related.value("anime").isObject())
            continue;

        const QJsonObject relatedAnime = related.value("anime").toObject();

        ShikimoriRelated item;
        item.relationText = related.value("relationText").toString();
        item.animeId      = toInt(relatedAnime.value("id"));
        item.name         = relatedAnime.value("name").toString();
        item.russianName  = relatedAnime.value("russian").toString();

        if (item.animeId <= 0)
            continue;

        info.related.append(item);

        if (!info.relatedIds.contains(item.animeId))
            info.relatedIds.append(item.animeId);
    }

    return info;
}

QJsonObject toJson(const ShikimoriAnimeInfo &info)
{
    QJsonObject object;

    object["v"] = info.cacheVersion;

    if (info.id > 0)
        object["id"] = info.id;

    if (!info.kind.isEmpty())
        object["kind"] = info.kind;

    if (!info.status.isEmpty())
        object["status"] = info.status;

    if (!info.airedOn.isEmpty())
        object["aired"] = info.airedOn;

    auto toArray = [](const QStringList &values) {
        QJsonArray array;

        for (const QString &value : values)
            array.append(value);

        return array;
    };

    if (!info.genres.isEmpty())
        object["genres"] = toArray(info.genres);

    if (!info.themes.isEmpty())
        object["themes"] = toArray(info.themes);

    if (!info.demographics.isEmpty())
        object["demographics"] = toArray(info.demographics);

    if (!info.studios.isEmpty())
        object["studios"] = toArray(info.studios);

    if (!info.relatedIds.isEmpty())
    {
        QJsonArray related;

        for (int id : info.relatedIds)
            related.append(id);

        object["related"] = related;
    }

    return object;
}

ShikimoriAnimeInfo fromJson(const QJsonObject &object)
{
    ShikimoriAnimeInfo info;

    if (object.isEmpty())
        return info;

    info.cacheVersion = toInt(object.value("v"));
    info.id      = toInt(object.value("id"));
    info.kind    = object.value("kind").toString();
    info.status  = object.value("status").toString();
    info.airedOn = object.value("aired").toString();

    auto toList = [](const QJsonValue &value) {
        QStringList list;

        for (const QJsonValue &item : value.toArray())
        {
            const QString text = item.toString().trimmed();

            if (!text.isEmpty())
                list.append(text);
        }

        return list;
    };

    info.genres       = toList(object.value("genres"));
    info.themes       = toList(object.value("themes"));
    info.demographics = toList(object.value("demographics"));
    info.studios      = toList(object.value("studios"));

    for (const QJsonValue &value : object.value("related").toArray())
    {
        const int id = toInt(value);

        if (id > 0 && !info.relatedIds.contains(id))
            info.relatedIds.append(id);
    }

    return info;
}

QString batchQuery(const QList<int> &ids)
{
    QStringList parts;

    for (int id : ids)
        parts.append(QString::number(id));

    // limit не может быть меньше числа запрошенных id
    const int limit = qMax(ids.size(), 50);

    return QStringLiteral(
        "{ animes(ids: \"%1\", limit: %2) {"
        "    id kind status airedOn { date }"
        "    genres { id russian kind }"
        "    studios { id name }"
        "    related { relationKind anime { id } }"
        "  }"
        "}"
        ).arg(parts.join(QLatin1Char(',')), QString::number(limit));
}

QString kindLabel(const QString &kind)
{
    if (kind == QLatin1String("tv"))
        return QStringLiteral("ТВ-сериал");

    if (kind == QLatin1String("movie"))
        return QStringLiteral("Фильм");

    if (kind == QLatin1String("ova"))
        return QStringLiteral("OVA");

    if (kind == QLatin1String("ona"))
        return QStringLiteral("ONA");

    if (kind == QLatin1String("special"))
        return QStringLiteral("Спешл");

    if (kind == QLatin1String("tv_special"))
        return QStringLiteral("ТВ-спешл");

    if (kind == QLatin1String("music"))
        return QStringLiteral("Клип");

    if (kind == QLatin1String("pv"))
        return QStringLiteral("PV");

    return kind;
}

QString statusLabel(const QString &status)
{
    if (status == QLatin1String("released"))
        return QStringLiteral("Вышло");

    if (status == QLatin1String("ongoing"))
        return QStringLiteral("Выходит");

    if (status == QLatin1String("anons"))
        return QStringLiteral("Анонс");

    return status;
}

QString ratingLabel(const QString &rating)
{
    if (rating == QLatin1String("g"))
        return QStringLiteral("0+");

    if (rating == QLatin1String("pg"))
        return QStringLiteral("6+");

    if (rating == QLatin1String("pg_13"))
        return QStringLiteral("13+");

    if (rating == QLatin1String("r"))
        return QStringLiteral("16+");

    if (rating == QLatin1String("r_plus"))
        return QStringLiteral("17+");

    if (rating == QLatin1String("rx"))
        return QStringLiteral("18+");

    return QString();
}

QString yearFromAired(const QString &airedOn)
{
    // Формат Shikimori: «2009-04-05»
    if (airedOn.size() >= 4)
        return airedOn.left(4);

    return QString();
}

QString formatAiredDate(const QString &airedOn)
{
    // Формат Shikimori: «2009-04-05»
    const QStringList parts = airedOn.split(QLatin1Char('-'));

    if (parts.size() >= 3
        && parts.at(0).size() == 4
        && !parts.at(1).isEmpty()
        && !parts.at(2).isEmpty())
    {
        return QStringLiteral("%1.%2.%3")
            .arg(parts.at(2), parts.at(1), parts.at(0));
    }

    return QString();
}

} // namespace ShikimoriInfo
