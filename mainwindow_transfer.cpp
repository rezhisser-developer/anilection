#include "mainwindow.h"

#include "animecardwidget.h"
#include "animelistview.h"
#include "categorywidget.h"
#include "collectionio.h"
#include "collectionstore.h"
#include "foldercardwidget.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProgressDialog>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <utility>

// ============================================================
// Экспорт и импорт коллекции
// ============================================================
// ============================================================
// Экспорт / импорт коллекции
// ============================================================

// Название списка → наш статус
static QString statusFromListName(const QString &name)
{
    const QString value = name.trimmed().toLower();

    if (value.isEmpty())
        return QString();

    // «Просмотрено» тоже содержит «смотр», поэтому проверяем раньше
    if (value.contains(QStringLiteral("просмотр")))
        return QStringLiteral("completed");

    if (value.contains(QStringLiteral("смотр")))
        return QStringLiteral("watching");

    if (value.contains(QStringLiteral("план")))
        return QStringLiteral("planned");

    if (value.contains(QStringLiteral("отлож")))
        return QStringLiteral("on_hold");

    if (value.contains(QStringLiteral("брош")))
        return QStringLiteral("dropped");

    return QString();
}

// Запись → название списка для импорта
static QString listNameForItem(const CollectionItem &item)
{
    if (item.status == QLatin1String("completed"))
        return QStringLiteral("Просмотрено");

    if (item.status == QLatin1String("watching"))
        return QStringLiteral("Смотрю");

    if (item.status == QLatin1String("planned"))
        return QStringLiteral("Планирую");

    if (item.status == QLatin1String("on_hold"))
        return QStringLiteral("Отложено");

    if (item.status == QLatin1String("dropped"))
        return QStringLiteral("Брошено");

    // Статус неизвестен — раскладываем по прогрессу
    if (item.episodes > 0 && item.airedEpisodes >= item.episodes)
        return QStringLiteral("Просмотрено");

    if (item.airedEpisodes > 0)
        return QStringLiteral("Смотрю");

    return QStringLiteral("Планирую");
}

QList<CollectionItem> MainWindow::collectItems() const
{
    QList<CollectionItem> items;
    QSet<int> seenIds;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        const QString status = statusFromListName(e.name);

        for (CategoryWidget *cat : e.view->categories())
        {
            // cards() включает и карточки из папок — для экспорта это верно:
            // папка это лишь группировка, статус задаёт список
            for (AnimeCardWidget *card : cat->cards())
            {
                if (card->shikimoriId() > 0
                    && seenIds.contains(card->shikimoriId()))
                {
                    continue;
                }

                if (card->shikimoriId() > 0)
                    seenIds.insert(card->shikimoriId());

                CollectionItem item;
                item.shikimoriId    = card->shikimoriId();
                item.originalName   = card->originalName();
                item.russianName    = card->russianName();
                item.episodes       = card->episodes();
                item.airedEpisodes  = card->airedEpisodes();
                item.shikimoriScore = card->shikimoriScore();
                item.personalScore  = card->personalScore();
                item.status         = status;

                items.append(item);
            }
        }
    }

    return items;
}

int MainWindow::totalAnimeCount() const
{
    int count = 0;

    for (const ListEntry &e : std::as_const(m_lists))
        for (CategoryWidget *cat : e.view->categories())
            count += cat->cards().size();

    return count;
}

void MainWindow::exportCollectionInteractive(QWidget *parent)
{
    QWidget *owner = parent ? parent : this;

    const QString malFilter    = QStringLiteral("MAL XML (*.xml)");
    const QString csvFilter    = QStringLiteral("Таблица CSV (*.csv)");
    const QString backupFilter =
        QStringLiteral("Резервная копия anilection (*.json)");

    const QString startPath =
        QDir(QStandardPaths::writableLocation(
                 QStandardPaths::DocumentsLocation))
            .filePath("anilection-export.xml");

    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        owner,
        "Экспорт коллекции",
        startPath,
        malFilter + ";;" + csvFilter + ";;" + backupFilter,
        &selectedFilter);

    if (path.isEmpty())
        return;

    const bool useCsv    = (selectedFilter == csvFilter);
    const bool useBackup = (selectedFilter == backupFilter);

    // Расширение подгоняем под выбранный в диалоге формат
    const QString wantedSuffix = useCsv ? "csv" : (useBackup ? "json" : "xml");

    if (QFileInfo(path).suffix().toLower() != wantedSuffix)
    {
        path = QDir(QFileInfo(path).path()).filePath(
            QFileInfo(path).completeBaseName() + "." + wantedSuffix);
    }

    bool ok = false;

    if (useBackup)
        ok = CollectionIO::exportNativeJson(path, buildCollectionJson());
    else if (useCsv)
        ok = CollectionIO::exportCsv(path, collectItems());
    else
        ok = CollectionIO::exportMalXml(path, collectItems());

    if (!ok)
    {
        QMessageBox::warning(owner, "Экспорт",
                             "Не удалось записать файл:\n" + path);
        return;
    }

    QMessageBox::information(owner, "Экспорт",
                             "Коллекция сохранена:\n" + path);
}

void MainWindow::importCollectionInteractive(QWidget *parent)
{
    QWidget *owner = parent ? parent : this;

    const QString filter =
        QStringLiteral("Все поддерживаемые (*.xml *.csv *.json);;"
                       "MAL XML (*.xml);;"
                       "Таблица CSV (*.csv);;"
                       "Резервная копия anilection (*.json)");

    const QString path = QFileDialog::getOpenFileName(
        owner,
        "Импорт коллекции",
        QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation),
        filter);

    if (path.isEmpty())
        return;

    const QString suffix = QFileInfo(path).suffix().toLower();
    QString error;

    // ---------- Резервная копия anilection ----------
    if (suffix == QLatin1String("json"))
    {
        QJsonObject root;

        if (!CollectionIO::importNativeJson(path, &root, &error))
        {
            QMessageBox::warning(owner, "Импорт", error);
            return;
        }

        const int before = totalAnimeCount();

        applyCollectionJson(root, true);

        saveCollection();
        updateAllCounters();

        QMessageBox::information(
            owner, "Импорт",
            QString("Добавлено карточек: %1").arg(totalAnimeCount() - before));

        return;
    }

    // ---------- MAL XML / CSV ----------
    QList<CollectionItem> items;

    const bool ok = (suffix == QLatin1String("csv"))
                        ? CollectionIO::importCsv(path, &items, &error)
                        : CollectionIO::importMalXml(path, &items, &error);

    if (!ok)
    {
        QMessageBox::warning(owner, "Импорт", error);
        return;
    }

    importItems(items,
                (suffix == QLatin1String("csv")) ? QStringLiteral("CSV")
                                                 : QStringLiteral("MAL"),
                owner);
}

void MainWindow::importItems(const QList<CollectionItem> &items,
                             const QString &sourceName,
                             QWidget *parent)
{
    QWidget *owner = parent ? parent : this;

    if (items.isEmpty())
    {
        QMessageBox::information(owner, "Импорт",
                                 "В файле не нашлось ни одной записи.");
        return;
    }

    // ---------- Что уже есть в коллекции ----------
    QSet<int> knownIds;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        for (CategoryWidget *cat : e.view->categories())
        {
            for (AnimeCardWidget *card : cat->cards())
            {
                if (card->shikimoriId() > 0)
                    knownIds.insert(card->shikimoriId());
            }
        }
    }

    QList<CollectionItem> fresh;

    for (const CollectionItem &item : items)
    {
        if (item.shikimoriId > 0 && knownIds.contains(item.shikimoriId))
            continue;

        fresh.append(item);

        if (item.shikimoriId > 0)
            knownIds.insert(item.shikimoriId);
    }

    const int skipped = items.size() - fresh.size();

    if (fresh.isEmpty())
    {
        QMessageBox::information(
            owner, "Импорт",
            QString("Все записи из файла уже есть в коллекции (%1).")
                .arg(items.size()));
        return;
    }

    // ---------- Постеры ----------
    QList<int> needPosters;

    for (const CollectionItem &item : fresh)
    {
        if (item.shikimoriId > 0
            && !QFile::exists(posterFilePath(item.shikimoriId)))
        {
            needPosters.append(item.shikimoriId);
        }
    }

    if (!needPosters.isEmpty())
        ensurePostersForIds(needPosters, owner);

    // ---------- Создаём карточки ----------
    const QString categoryName = QStringLiteral("Импорт из %1").arg(sourceName);

    m_loading = true;

    for (const CollectionItem &item : fresh)
    {
        const QString listName = listNameForItem(item);

        ListEntry *entry = findEntryByName(listName);

        if (!entry)
        {
            addList(listName);
            entry = &m_lists.last();
        }

        CategoryWidget *cat = entry->view->categoryByName(categoryName);

        if (!cat)
            cat = entry->view->addCategory(categoryName);

        QJsonObject obj;
        obj["shikimoriId"]    = item.shikimoriId;
        obj["name"]           = item.originalName;
        obj["russianName"]    = item.russianName;
        obj["episodes"]       = item.episodes;
        obj["airedEpisodes"]  = item.airedEpisodes;
        obj["shikimoriScore"] = item.shikimoriScore;
        obj["personalScore"]  = item.personalScore;
        obj["posterPath"]     = (item.shikimoriId > 0)
                                    ? posterFilePath(item.shikimoriId)
                                    : QString();

        cat->addCard(createCardFromJson(obj));
    }

    m_loading = false;

    saveCollection();
    updateAllCounters();

    QMessageBox::information(
        owner, "Импорт",
        QString("Импортировано: %1\nПропущено (уже есть): %2")
            .arg(fresh.size())
            .arg(skipped));
}

// ============================================================
// Обновление постеров всей коллекции
// ============================================================

void MainWindow::refreshPostersInteractive(QWidget *parent)
{
    QWidget *owner = parent ? parent : this;

    // Собираем уникальные id всех карточек
    QSet<int> idSet;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        for (CategoryWidget *cat : e.view->categories())
        {
            for (AnimeCardWidget *card : cat->cards())
            {
                if (card->shikimoriId() > 0)
                    idSet.insert(card->shikimoriId());
            }
        }
    }

    if (idSet.isEmpty())
    {
        QMessageBox::information(owner, "Постеры",
                                 "В коллекции нет карточек с Shikimori id.");
        return;
    }

    QList<int> ids = idSet.values();
    std::sort(ids.begin(), ids.end());

    const int answer = QMessageBox::question(
        owner, "Обновить постеры",
        QString("Перекачать постеры для %1 аниме в исходном качестве?\n\n"
                "Сейчас в кэше версии, сжатые в PNG, — они занимают больше "
                "места. Обновление скачает оригиналы с Shikimori "
                "(примерно %2 МБ) и сделает новые миниатюры.\n\n"
                "Это может занять несколько минут.")
            .arg(ids.size())
            .arg(ids.size() * 300 / 1024),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes);

    if (answer != QMessageBox::Yes)
        return;

    ensurePostersForIds(ids, owner, true);

    // Постеры могли появиться в новом формате — обновляем пути в JSON
    saveCollection();

    QMessageBox::information(
        owner, "Постеры",
        QString("Готово. Обработано постеров: %1").arg(ids.size()));
}

void MainWindow::ensurePostersForIds(const QList<int> &ids, QWidget *parent,
                                     bool force)
{
    if (ids.isEmpty() || !m_network)
        return;

    QProgressDialog progress(force ? "Обновление постеров..."
                                   : "Загрузка постеров...",
                             "Отмена", 0, ids.size(),
                             parent ? parent : this);
    progress.setWindowTitle(force ? "Обновление постеров" : "Импорт");
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);

    const int batchSize = 50;

    for (int start = 0; start < ids.size(); start += batchSize)
    {
        if (progress.wasCanceled())
            break;

        // ---------- Запрашиваем URL постеров пачкой ----------
        QStringList chunk;

        for (int i = start; i < qMin(start + batchSize, ids.size()); ++i)
            chunk << QString::number(ids.at(i));

        const QString query = QString(
            "{ animes(ids: \"%1\", limit: %2) {"
            "    id"
            "    poster { originalUrl mainUrl }"
            "  }"
            "}"
            ).arg(chunk.join(QLatin1Char(',')),
                  QString::number(batchSize));

        QJsonObject body;
        body["query"] = query;

        QNetworkRequest request(QUrl("https://shikimori.io/api/graphql"));
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          "application/json");
        request.setRawHeader("User-Agent", "anilection/1.0");

        QNetworkReply *reply = m_network->post(
            request, QJsonDocument(body).toJson());

        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished,
                         &loop, &QEventLoop::quit);
        loop.exec();

        if (reply->error() == QNetworkReply::NoError)
        {
            const QJsonArray animes =
                QJsonDocument::fromJson(reply->readAll())
                    .object()
                    .value("data").toObject()
                    .value("animes").toArray();

            for (const QJsonValue &value : animes)
            {
                const QJsonObject anime = value.toObject();

                const QJsonValue idValue = anime.value("id");
                const int animeId = idValue.isDouble()
                                        ? idValue.toInt()
                                        : idValue.toString().toInt();

                if (animeId <= 0)
                    continue;

                if (!force && QFile::exists(posterFilePath(animeId)))
                    continue;

                const QJsonObject poster = anime.value("poster").toObject();

                QString url = poster.value("originalUrl").toString();

                if (url.isEmpty())
                    url = poster.value("mainUrl").toString();

                if (url.isEmpty())
                    continue;

                // Перекачиваем: старые файлы убираем, чтобы кэш не подсунул их
                if (force)
                    CollectionStore::removePosterFiles(animeId);

                CollectionStore::loadOrDownloadPoster(m_network, animeId, url);
            }
        }

        reply->deleteLater();

        progress.setValue(qMin(start + batchSize, ids.size()));
    }
}
