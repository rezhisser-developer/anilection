#include "collectionio.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace
{

// ============================================================
// Общие помощники
// ============================================================

// Приводим статус из чужого файла к нашим ключам
QString normalizeStatus(const QString &raw)
{
    const QString value = raw.trimmed().toLower();

    if (value.isEmpty())
        return QString();

    // «Просмотрено» тоже содержит «смотр», поэтому проверяем раньше
    if (value.startsWith("complet")
        || value.contains("просмотр")
        || value == "finished")
    {
        return QStringLiteral("completed");
    }

    if (value.startsWith("watch")
        || value.startsWith("current")
        || value.startsWith("rewatch")
        || value.contains("смотр"))
    {
        return QStringLiteral("watching");
    }

    if (value.startsWith("plan") || value.contains("план"))
        return QStringLiteral("planned");

    if (value.startsWith("on-hold")
        || value.startsWith("onhold")
        || value.startsWith("on hold")
        || value.contains("отлож"))
    {
        return QStringLiteral("on_hold");
    }

    if (value.startsWith("drop") || value.contains("брош"))
        return QStringLiteral("dropped");

    return QString();
}

// Статус для экспорта в MAL XML
QString malStatus(const CollectionItem &item)
{
    if (item.status == QLatin1String("watching"))
        return QStringLiteral("Watching");

    if (item.status == QLatin1String("completed"))
        return QStringLiteral("Completed");

    if (item.status == QLatin1String("planned"))
        return QStringLiteral("Plan to Watch");

    if (item.status == QLatin1String("on_hold"))
        return QStringLiteral("On-Hold");

    if (item.status == QLatin1String("dropped"))
        return QStringLiteral("Dropped");

    // Статус неизвестен — догадываемся по прогрессу
    if (item.episodes > 0 && item.airedEpisodes >= item.episodes)
        return QStringLiteral("Completed");

    if (item.airedEpisodes > 0)
        return QStringLiteral("Watching");

    return QStringLiteral("Plan to Watch");
}

// Заголовок для MAL/AniList: там матчинг идёт по оригинальному названию,
// поэтому русское имя оставляем только как запасной вариант
QString exportTitle(const CollectionItem &item)
{
    if (!item.originalName.trimmed().isEmpty())
        return item.originalName.trimmed();

    return item.russianName.trimmed();
}

// ---------- CSV ----------

QString csvField(const QString &value)
{
    if (value.contains(QLatin1Char(';'))
        || value.contains(QLatin1Char('"'))
        || value.contains(QLatin1Char('\n'))
        || value.contains(QLatin1Char('\r')))
    {
        QString escaped = value;
        escaped.replace(QLatin1Char('"'), QLatin1String("\"\""));

        return QLatin1Char('"') + escaped + QLatin1Char('"');
    }

    return value;
}

QStringList splitCsvLine(const QString &line)
{
    QStringList fields;
    QString     field;
    bool        quoted = false;

    for (int i = 0; i < line.size(); ++i)
    {
        const QChar ch = line.at(i);

        if (quoted)
        {
            if (ch == QLatin1Char('"'))
            {
                // Две кавычки подряд — это одна кавычка в значении
                if (i + 1 < line.size()
                    && line.at(i + 1) == QLatin1Char('"'))
                {
                    field.append(QLatin1Char('"'));
                    ++i;
                }
                else
                {
                    quoted = false;
                }
            }
            else
            {
                field.append(ch);
            }

            continue;
        }

        if (ch == QLatin1Char('"'))
        {
            quoted = true;
        }
        else if (ch == QLatin1Char(';'))
        {
            fields.append(field);
            field.clear();
        }
        else
        {
            field.append(ch);
        }
    }

    fields.append(field);

    return fields;
}

} // namespace

namespace CollectionIO
{

// ============================================================
// MAL XML — экспорт
// ============================================================

bool exportMalXml(const QString &filePath,
                  const QList<CollectionItem> &items)
{
    QSaveFile file(filePath);

    if (!file.open(QIODevice::WriteOnly))
        return false;

    int watching  = 0;
    int completed = 0;
    int onHold    = 0;
    int dropped   = 0;
    int planned   = 0;

    for (const CollectionItem &item : items)
    {
        const QString status = malStatus(item);

        if (status == QLatin1String("Watching"))
            ++watching;
        else if (status == QLatin1String("Completed"))
            ++completed;
        else if (status == QLatin1String("On-Hold"))
            ++onHold;
        else if (status == QLatin1String("Dropped"))
            ++dropped;
        else
            ++planned;
    }

    QXmlStreamWriter xml(&file);
    xml.setAutoFormatting(true);
    xml.setAutoFormattingIndent(2);

    xml.writeStartDocument(QStringLiteral("1.0"));

    xml.writeStartElement(QStringLiteral("myanimelist"));

    // ---------- myinfo ----------
    xml.writeStartElement(QStringLiteral("myinfo"));
    xml.writeTextElement(QStringLiteral("user_id"), QStringLiteral("0"));
    xml.writeTextElement(QStringLiteral("user_name"),
                         QStringLiteral("anilection"));
    xml.writeTextElement(QStringLiteral("user_export_type"),
                         QStringLiteral("1"));
    xml.writeTextElement(QStringLiteral("user_total_anime"),
                         QString::number(items.size()));
    xml.writeTextElement(QStringLiteral("user_total_watching"),
                         QString::number(watching));
    xml.writeTextElement(QStringLiteral("user_total_completed"),
                         QString::number(completed));
    xml.writeTextElement(QStringLiteral("user_total_onhold"),
                         QString::number(onHold));
    xml.writeTextElement(QStringLiteral("user_total_dropped"),
                         QString::number(dropped));
    xml.writeTextElement(QStringLiteral("user_total_plantowatch"),
                         QString::number(planned));
    xml.writeEndElement(); // myinfo

    // ---------- anime ----------
    for (const CollectionItem &item : items)
    {
        xml.writeStartElement(QStringLiteral("anime"));

        xml.writeTextElement(QStringLiteral("series_animedb_id"),
                             QString::number(item.shikimoriId));
        xml.writeTextElement(QStringLiteral("series_title"),
                             exportTitle(item));
        xml.writeTextElement(QStringLiteral("series_type"),
                             QStringLiteral("TV"));
        xml.writeTextElement(QStringLiteral("series_episodes"),
                             QString::number(item.episodes));
        xml.writeTextElement(QStringLiteral("my_id"), QStringLiteral("0"));
        xml.writeTextElement(QStringLiteral("my_watched_episodes"),
                             QString::number(item.airedEpisodes));
        xml.writeTextElement(QStringLiteral("my_start_date"),
                             QStringLiteral("0000-00-00"));
        xml.writeTextElement(QStringLiteral("my_finish_date"),
                             QStringLiteral("0000-00-00"));
        xml.writeTextElement(QStringLiteral("my_rated"), QString());
        // В MAL оценка целая, поэтому округляем
        xml.writeTextElement(QStringLiteral("my_score"),
                             QString::number(qRound(item.personalScore)));
        xml.writeTextElement(QStringLiteral("my_dvd"), QString());
        xml.writeTextElement(QStringLiteral("my_storage"), QString());
        xml.writeTextElement(QStringLiteral("my_status"),
                             malStatus(item));
        xml.writeTextElement(QStringLiteral("my_comments"), QString());
        xml.writeTextElement(QStringLiteral("my_times_watched"),
                             QStringLiteral("0"));
        xml.writeTextElement(QStringLiteral("my_rewatch_value"), QString());
        xml.writeTextElement(QStringLiteral("my_priority"), QString());
        xml.writeTextElement(QStringLiteral("my_tags"), QString());
        xml.writeTextElement(QStringLiteral("my_rewatching"),
                             QStringLiteral("0"));
        xml.writeTextElement(QStringLiteral("my_rewatching_ep"),
                             QStringLiteral("0"));
        xml.writeTextElement(QStringLiteral("my_discuss"),
                             QStringLiteral("1"));
        xml.writeTextElement(QStringLiteral("my_sns"),
                             QStringLiteral("default"));
        xml.writeTextElement(QStringLiteral("update_on_import"),
                             QStringLiteral("1"));

        xml.writeEndElement(); // anime
    }

    xml.writeEndElement(); // myanimelist
    xml.writeEndDocument();

    return file.commit();
}

// ============================================================
// MAL XML — импорт
// ============================================================

bool importMalXml(const QString &filePath,
                  QList<CollectionItem> *items,
                  QString *error)
{
    if (!items)
        return false;

    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = QStringLiteral("Не удалось открыть файл.");

        return false;
    }

    QXmlStreamReader xml(&file);

    CollectionItem current;
    bool          insideAnime     = false;
    bool          foundAnimeBlock = false;

    while (!xml.atEnd())
    {
        xml.readNext();

        if (xml.hasError())
            break;

        if (xml.isStartElement())
        {
            const QString name = xml.name().toString();

            if (name == QLatin1String("anime"))
            {
                current = CollectionItem();
                insideAnime = true;
                foundAnimeBlock = true;
                continue;
            }

            if (!insideAnime)
                continue;

            const QString text = xml.readElementText().trimmed();

            if (name == QLatin1String("series_animedb_id"))
                current.shikimoriId = text.toInt();
            else if (name == QLatin1String("series_title"))
                current.originalName = text;
            else if (name == QLatin1String("series_episodes"))
                current.episodes = text.toInt();
            else if (name == QLatin1String("my_watched_episodes"))
                current.airedEpisodes = text.toInt();
            else if (name == QLatin1String("my_score"))
                current.personalScore = text.toDouble();
            else if (name == QLatin1String("my_status"))
                current.status = normalizeStatus(text);

            continue;
        }

        if (xml.isEndElement() && xml.name() == QLatin1String("anime"))
        {
            insideAnime = false;

            // Совсем пустые записи пропускаем
            if (!current.originalName.isEmpty() || current.shikimoriId > 0)
                items->append(current);

            continue;
        }
    }

    if (xml.hasError())
    {
        if (error)
        {
            *error = QStringLiteral("Файл XML повреждён: %1")
                         .arg(xml.errorString());
        }

        return false;
    }

    if (!foundAnimeBlock)
    {
        if (error)
            *error = QStringLiteral("В файле не нашлось записей <anime>.");

        return false;
    }

    return true;
}

// ============================================================
// CSV — экспорт
// ============================================================

bool exportCsv(const QString &filePath,
               const QList<CollectionItem> &items)
{
    QSaveFile file(filePath);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;

    QStringList lines;

    lines.append(QStringLiteral(
        "id;title;russian;episodes;watched;personal_score;"
        "shikimori_score;status"));

    for (const CollectionItem &item : items)
    {
        QStringList fields;
        fields << QString::number(item.shikimoriId);
        fields << csvField(item.originalName);
        fields << csvField(item.russianName);
        fields << QString::number(item.episodes);
        fields << QString::number(item.airedEpisodes);
        fields << QString::number(item.personalScore, 'f', 1);
        fields << QString::number(item.shikimoriScore, 'f', 2);
        fields << csvField(item.status);

        lines.append(fields.join(QLatin1Char(';')));
    }

    // BOM в начале — иначе Excel на русской Windows прочитает UTF-8
    // как ANSI и покажет кракозябры вместо названий
    QByteArray data("\xEF\xBB\xBF");
    data += lines.join(QStringLiteral("\r\n")).toUtf8() + "\r\n";

    if (file.write(data) != data.size())
        return false;

    return file.commit();
}

// ============================================================
// CSV — импорт
// ============================================================

bool importCsv(const QString &filePath,
               QList<CollectionItem> *items,
               QString *error)
{
    if (!items)
        return false;

    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        if (error)
            *error = QStringLiteral("Не удалось открыть файл.");

        return false;
    }

    QString content = QString::fromUtf8(file.readAll());
    file.close();

    // Убираем BOM, который мы сами пишем для Excel
    if (content.startsWith(QChar(0xFEFF)))
        content.remove(0, 1);

    const QStringList lines = content.split(QLatin1Char('\n'));

    bool firstLine = true;

    for (const QString &rawLine : lines)
    {
        QString line = rawLine;

        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);

        if (line.trimmed().isEmpty())
            continue;

        const QStringList fields = splitCsvLine(line);

        // Шапка: первая строка начинается с «id»
        if (firstLine)
        {
            firstLine = false;

            if (!fields.isEmpty()
                && fields.first().trimmed().compare(
                       QLatin1String("id"), Qt::CaseInsensitive) == 0)
            {
                continue;
            }
        }

        if (fields.size() < 2)
            continue;

        CollectionItem item;

        item.shikimoriId    = fields.value(0).trimmed().toInt();
        item.originalName   = fields.value(1).trimmed();
        item.russianName    = fields.value(2).trimmed();
        item.episodes       = fields.value(3).trimmed().toInt();
        item.airedEpisodes  = fields.value(4).trimmed().toInt();
        item.personalScore  = fields.value(5).trimmed().toDouble();
        item.shikimoriScore = fields.value(6).trimmed().toDouble();
        item.status         = normalizeStatus(fields.value(7));

        if (item.originalName.isEmpty() && item.shikimoriId <= 0)
            continue;

        items->append(item);
    }

    if (items->isEmpty())
    {
        if (error)
            *error = QStringLiteral("В файле не нашлось ни одной записи.");

        return false;
    }

    return true;
}

// ============================================================
// Резервная копия anilection (JSON)
// ============================================================

bool exportNativeJson(const QString &filePath,
                      const QJsonObject &root)
{
    QSaveFile file(filePath);

    if (!file.open(QIODevice::WriteOnly))
        return false;

    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));

    return file.commit();
}

bool importNativeJson(const QString &filePath,
                      QJsonObject *root,
                      QString *error)
{
    if (!root)
        return false;

    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = QStringLiteral("Не удалось открыть файл.");

        return false;
    }

    const QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError)
    {
        if (error)
            *error = QStringLiteral("Файл повреждён: %1")
                         .arg(parseError.errorString());

        return false;
    }

    if (!document.isObject())
    {
        if (error)
            *error = QStringLiteral("Это не резервная копия anilection.");

        return false;
    }

    const QJsonObject object = document.object();

    if (!object.value(QStringLiteral("lists")).isArray())
    {
        if (error)
            *error = QStringLiteral("В файле нет списков коллекции.");

        return false;
    }

    *root = object;

    return true;
}

} // namespace CollectionIO
