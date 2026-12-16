#include "mainwindow.h"

#include "animecardwidget.h"
#include "animations.h"
#include "animelistview.h"
#include "categorywidget.h"
#include "collectionstore.h"
#include "foldercardwidget.h"
#include "flowlayout.h"
#include <QApplication>
#include <QStackedWidget>
#include <QVBoxLayout>
#include "listdropbutton.h"

#include <QDebug>
#include <QDir>
#include <QCoreApplication>
#include <QUuid>
#include <QFileInfoList>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QSaveFile>
#include <QSet>
#include <QHash>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>

#include <utility>

// ============================================================
// Хранение коллекции: JSON, сохранение и загрузка
// ============================================================
// ============================================================
// Создание карточки из JSON
// ============================================================

QString MainWindow::cardKey(int id, const QString &russianName)
{
    return QString::number(id) + QChar(31) + russianName;
}

AnimeCardWidget *MainWindow::createCardFromJson(const QJsonObject &obj)
{
    int     id       = obj.value("shikimoriId").toInt();
    QString name     = obj.value("name").toString();
    QString rusName  = obj.value("russianName").toString();
    int     episodes = obj.value("episodes").toInt();
    int     aired    = obj.value("airedEpisodes").toInt();
    double  shScore  = obj.value("shikimoriScore").toDouble();
    double  persScore = obj.value("personalScore").toDouble();
    QString posterPath = obj.value("posterPath").toString();

    // В новых файлах путь относительный (от папки данных) —
    // разворачиваем его, чтобы коллекция пережила перенос папки
    if (!posterPath.isEmpty() && QDir::isRelativePath(posterPath))
        posterPath = QDir(dataDir()).filePath(posterPath);

    // Путь мог оказаться недействительным (перенесли папку данных,
    // сменили компьютер) — тогда ищем постер по стандартному месту
    if (id > 0 && (posterPath.isEmpty() || !QFile::exists(posterPath)))
        posterPath = posterFilePath(id);

    QPixmap poster;

    // Кэш постеров в памяти: при отмене и перестройке интерфейса
    // карточки создаются заново, и без кэша приходилось бы каждый раз
    // читать все превью с диска (это и давало задержку в секунду)
    static QHash<QString, QPixmap> posterCache;

    // ---------- Пытаемся грузить thumb (быстро) ----------
    if (id > 0)
    {
        QString thumbPath = thumbFilePath(id);

        if (QFile::exists(thumbPath))
        {
            auto cached = posterCache.constFind(thumbPath);

            if (cached != posterCache.constEnd())
            {
                poster = cached.value();
            }
            else
            {
                poster.load(thumbPath);

                if (!poster.isNull() && posterCache.size() < 800)
                    posterCache.insert(thumbPath, poster);
            }
        }
        else if (!posterPath.isEmpty() && QFile::exists(posterPath))
        {
            // Thumb ещё нет — грузим полный и создаём thumb (миграция)
            QPixmap full;
            if (full.load(posterPath))
            {
                poster = full.scaled(
                    280, 400,
                    Qt::KeepAspectRatioByExpanding,
                    Qt::SmoothTransformation
                    );

                CollectionStore::saveThumbnail(poster.toImage(), id);
            }
        }
    }
    else if (!posterPath.isEmpty() && QFile::exists(posterPath))
    {
        poster.load(posterPath);
    }

    AnimeCardWidget *card = new AnimeCardWidget();
    card->setData(id, poster, name, rusName,
                  episodes, aired, shScore, persScore, posterPath);
    card->setWatchedDate(obj.value("watchedDate").toString());

    // uid из файла; у старых карточек его нет — выдаём новый
    QString uid = obj.value("uid").toString();

    if (uid.isEmpty())
        uid = QUuid::createUuid().toString(QUuid::WithoutBraces);

    card->setUid(uid);

    connectCardSignals(card);

    return card;
}

// ============================================================
// Сохранение в JSON
// ============================================================

QJsonObject MainWindow::buildCollectionJson() const
{
    QJsonObject root;
    root["version"] = 5;   // 5 — появился кэш данных для фильтров

    QJsonArray listsArray;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        QJsonObject listObj;
        listObj["name"] = e.name;
        listObj["showCount"] = e.showCount;

        QJsonArray catsArray;

        for (CategoryWidget *cat : e.view->categories())
        {
            QJsonObject catObj;
            catObj["name"] = cat->name();
            catObj["showCount"] = cat->showCount();

            QJsonArray itemsArray;

            // Один раз собираем карточки, лежащие в папках: иначе для
            // каждой карточки пришлось бы пересканировать все папки
            QSet<AnimeCardWidget*> cardsInFolders;

            for (FolderCardWidget *fld : cat->folders())
                for (AnimeCardWidget *c : fld->cards())
                    cardsInFolders.insert(c);

            // Идём в том порядке, в котором элементы лежат в layout
            for (QWidget *w : cat->orderedWidgets())
            {
                if (auto *card = qobject_cast<AnimeCardWidget*>(w))
                {
                    // Пропускаем карточки, лежащие в папках —
                    // они сохраняются внутри своих папок
                    if (cardsInFolders.contains(card))
                        continue;

                    QJsonObject obj;
                    obj["type"]           = "card";
                    obj["shikimoriId"]    = card->shikimoriId();
                    obj["name"]           = card->originalName();
                    obj["russianName"]    = card->russianName();
                    obj["episodes"]       = card->episodes();
                    obj["airedEpisodes"]  = card->airedEpisodes();
                    obj["shikimoriScore"] = card->shikimoriScore();
                    obj["personalScore"]  = card->personalScore();
                    obj["posterPath"]     = portablePosterPath(card->posterPath());
                    obj["watchedDate"]    = card->watchedDate();
                    obj["uid"]            = card->uid();

                    itemsArray.append(obj);
                }
                else if (auto *fld = qobject_cast<FolderCardWidget*>(w))
                {
                    QJsonObject fldObj;
                    fldObj["type"] = "folder";
                    fldObj["name"] = fld->name();
                    fldObj["open"] = fld->isOpen();   // ← состояние открытости
                    fldObj["titleExpanded"] = fld->titleExpanded();
                    fldObj["uid"] = fld->uid();

                    QJsonArray cardsArray;

                    for (AnimeCardWidget *card : fld->cards())
                    {
                        QJsonObject obj;
                        obj["shikimoriId"]    = card->shikimoriId();
                        obj["name"]           = card->originalName();
                        obj["russianName"]    = card->russianName();
                        obj["episodes"]       = card->episodes();
                        obj["airedEpisodes"]  = card->airedEpisodes();
                        obj["shikimoriScore"] = card->shikimoriScore();
                        obj["personalScore"]  = card->personalScore();
                        obj["posterPath"]     = portablePosterPath(card->posterPath());
                        obj["watchedDate"]    = card->watchedDate();
                        obj["uid"]            = card->uid();

                        cardsArray.append(obj);
                    }

                    fldObj["cards"] = cardsArray;
                    itemsArray.append(fldObj);
                }
            }

            catObj["items"] = itemsArray;
            catsArray.append(catObj);
        }

        listObj["categories"] = catsArray;
        listsArray.append(listObj);
    }

    root["lists"] = listsArray;

    // ---------- Кэш для фильтров: id -> жанры/студии/тип/год ----------
    if (!m_animeInfo.isEmpty())
    {
        QJsonObject infoObject;

        for (auto it = m_animeInfo.cbegin(); it != m_animeInfo.cend(); ++it)
        {
            if (it.key() <= 0)
                continue;

            infoObject[QString::number(it.key())] =
                ShikimoriInfo::toJson(it.value());
        }

        root["animeInfo"] = infoObject;
    }

    return root;
}


// Ротация резервных копий: последние 10 в папке backups рядом с коллекцией
static void rotateBackups(const QString &collectionPath)
{
    QDir dir = QFileInfo(collectionPath).dir();

    if (!dir.exists("backups") && !dir.mkpath("backups"))
        return;

    QDir backups(dir.filePath("backups"));

    const QString stamp =
        QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");

    QString target = backups.filePath(QString("collection_%1.json").arg(stamp));

    // Если в одну секунду сохранили дважды — добавим счётчик
    int n = 2;

    while (QFile::exists(target))
    {
        target = backups.filePath(
            QString("collection_%1_%2.json").arg(stamp).arg(n++));
    }

    QFile::copy(collectionPath, target);

    // Оставляем 10 самых свежих
    const QFileInfoList files = backups.entryInfoList(
        QStringList() << "collection_*.json",
        QDir::Files, QDir::Time | QDir::Reversed);

    for (int i = 0; i < files.size() - 10; ++i)
        backups.remove(files.at(i).fileName());
}

void MainWindow::saveCollection()
{
    // Пока идёт загрузка, сохранять нельзя: файл был бы перезаписан
    // частично загруженной коллекцией
    if (m_loading)
        return;

    const QJsonObject root = buildCollectionJson();

    writeCollectionFile(root);
}

// Запись уже готового JSON коллекции
void MainWindow::writeCollectionFile(const QJsonObject &root)
{
    QDir dir(dataDir());
    if (!dir.exists())
        dir.mkpath(".");

    const QString path = collectionFilePath();

    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);

    // Если содержимое не изменилось — не пишем и не копируем резервные копии
    static QByteArray lastWritten;
    if (data == lastWritten)
        return;

    // Страховка: предыдущая версия файла остаётся рядом как .backup,
    // а ещё копии складываются в папку backups (последние 10).
    // Копию в backups делаем не чаще раза в минуту — при частых действиях
    // (перенос, переименование) это заметная экономия диска
    if (QFile::exists(path))
    {
        const QString backupPath = path + QStringLiteral(".backup");

        QFile::remove(backupPath);
        QFile::copy(path, backupPath);

        static QDateTime lastRotate;
        const QDateTime now = QDateTime::currentDateTime();

        if (!lastRotate.isValid() || lastRotate.msecsTo(now) >= 60000)
        {
            rotateBackups(path);
            lastRotate = now;
        }
    }

    // QSaveFile пишет во временный файл и подменяет его атомарно:
    // при внезапном завершении collection.json не останется обрезанным
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        qWarning() << "Не могу открыть файл:"
                   << file.errorString();
        return;
    }

    file.write(data);

    if (!file.commit())
        qWarning() << "Не могу сохранить файл:" << file.errorString();
    else
        lastWritten = data;
}

// ============================================================
// Загрузка из JSON
// ============================================================

bool MainWindow::loadCollection()
{
    QFile file(collectionFilePath());
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QByteArray data = file.readAll();
    file.close();

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError)
    {
        qWarning() << "JSON error:" << err.errorString();
        return false;
    }

    if (!doc.isObject())
        return false;

    const QJsonObject root = doc.object();

    if (root.value("lists").toArray().isEmpty())
        return false;

    applyCollectionJson(root, false);

    return true;
}

// ============================================================
// Построение коллекции из JSON
// ============================================================

void MainWindow::applyCollectionJson(const QJsonObject &root, bool merge)
{
    const QJsonArray listsArray = root.value("lists").toArray();

    if (listsArray.isEmpty())
        return;

    // id, которые уже есть в коллекции — чтобы импорт не плодил дубли
    QSet<int> knownIds;
    if (merge)
    {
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
    }

    // ---------- Кэш данных для фильтров ----------
    const QJsonObject infoObject = root.value("animeInfo").toObject();

    if (!merge)
        m_animeInfo.clear();

    for (auto it = infoObject.constBegin(); it != infoObject.constEnd(); ++it)
    {
        const int id = it.key().toInt();

        if (id <= 0 || !it.value().isObject())
            continue;

        m_animeInfo[id] = ShikimoriInfo::fromJson(it.value().toObject());
    }

    // Пока строим коллекцию, сигналы changed() не должны трогать файл
    m_loading = true;

    for (const QJsonValue &v : std::as_const(listsArray))
    {
        if (!v.isObject())
            continue;

        QJsonObject listObj = v.toObject();
        QString listName = listObj.value("name").toString();
        if (listName.isEmpty())
            continue;

        ListEntry *entry = merge ? findEntryByName(listName) : nullptr;

        if (!entry)
        {
            addList(listName);
            entry = &m_lists.last();
        }

        // Показывать ли количество аниме у названия списка
        entry->showCount = listObj.value("showCount").toBool(true);

        QJsonArray catsArray = listObj.value("categories").toArray();

        // ---------- Миграция v1 (без категорий) ----------
        if (catsArray.isEmpty())
        {
            QJsonArray oldAnime = listObj.value("anime").toArray();

            if (!oldAnime.isEmpty())
            {
                CategoryWidget *cat = merge
                                          ? entry->view->categoryByName("Разное")
                                          : nullptr;

                if (!cat)
                    cat = entry->view->addCategory("Разное");

                for (const QJsonValue &av : std::as_const(oldAnime))
                {
                    if (!av.isObject())
                        continue;

                    AnimeCardWidget *card =
                        createCardFromJson(av.toObject());

                    if (merge && !m_restoring && card->shikimoriId() > 0
                        && knownIds.contains(card->shikimoriId()))
                    {
                        delete card;
                        continue;
                    }

                    if (card->shikimoriId() > 0)
                        knownIds.insert(card->shikimoriId());

                    cat->addCard(card);
                }
            }

            continue;
        }

        // ---------- v2 / v3 / v4 ----------
        for (const QJsonValue &cv : std::as_const(catsArray))
        {
            if (!cv.isObject())
                continue;

            QJsonObject catObj = cv.toObject();
            QString catName = catObj.value("name").toString();
            if (catName.isEmpty())
                continue;

            CategoryWidget *cat = merge
                                      ? entry->view->categoryByName(catName)
                                      : nullptr;

            if (!cat)
                cat = entry->view->addCategory(catName);

            // Видимость счётчика карточек (по умолчанию показываем)
            cat->setShowCount(catObj.value("showCount").toBool(true));

            QJsonArray itemsArray = catObj.value("items").toArray();

            // v2 (только anime, без items)
            if (itemsArray.isEmpty())
                itemsArray = catObj.value("anime").toArray();

            for (const QJsonValue &iv : std::as_const(itemsArray))
            {
                if (!iv.isObject())
                    continue;

                QJsonObject itemObj = iv.toObject();
                QString type = itemObj.value("type").toString();

                // v2 — без type, значит карточка
                if (type.isEmpty())
                    type = "card";

                if (type == "card")
                {
                    AnimeCardWidget *card =
                        createCardFromJson(itemObj);

                    if (merge && !m_restoring && card->shikimoriId() > 0
                        && knownIds.contains(card->shikimoriId()))
                    {
                        delete card;
                        continue;
                    }

                    if (card->shikimoriId() > 0)
                        knownIds.insert(card->shikimoriId());

                    cat->addCard(card);
                }
                else if (type == "folder")
                {
                    QString folderName =
                        itemObj.value("name").toString();

                    // При импорте добавляем в папку с тем же именем
                    FolderCardWidget *folder = nullptr;

                    if (merge)
                    {
                        for (FolderCardWidget *existing : cat->folders())
                        {
                            if (existing->name() == folderName)
                            {
                                folder = existing;
                                break;
                            }
                        }
                    }

                    if (!folder)
                    {
                        folder = new FolderCardWidget();
                        folder->setName(folderName);

                        QString folderUid = itemObj.value("uid").toString();

                        if (folderUid.isEmpty())
                            folderUid = QUuid::createUuid().toString(
                                QUuid::WithoutBraces);

                        folder->setUid(folderUid);
                        folder->setTitleExpanded(
                            itemObj.value("titleExpanded").toBool(false));
                        cat->addFolder(folder);

                        connectFolderSignals(folder, cat);

                        // Восстанавливаем состояние открытости
                        if (itemObj.value("open").toBool(false))
                        {
                            // Блокируем сигналы, чтобы не триггерить сохранение
                            QSignalBlocker blocker(folder);
                            folder->setOpen(true);
                        }
                    }

                    QJsonArray cardsArray =
                        itemObj.value("cards").toArray();

                    for (const QJsonValue &fcv : std::as_const(cardsArray))
                    {
                        if (!fcv.isObject())
                            continue;

                        AnimeCardWidget *card =
                            createCardFromJson(fcv.toObject());

                        // Дубли отсекаем только при импорте: при обычной
                        // загрузке копии (Ctrl+V) должны сохраняться
                        if (merge && !m_restoring && card->shikimoriId() > 0
                            && knownIds.contains(card->shikimoriId()))
                        {
                            delete card;
                            continue;
                        }

                        if (card->shikimoriId() > 0)
                            knownIds.insert(card->shikimoriId());

                        folder->addCard(card);
                    }
                }
            }
        }
    }

    m_loading = false;
}


// ============================================================
// Отмена действий и буфер обмена
// ============================================================

// Запомнить состояние перед действием
void MainWindow::beginUndoStep()
{
    if (m_restoring || m_loading)
        return;

    // Новое действие — повтор больше не имеет смысла
    m_redoStack.clear();

    m_undoStack.append(buildCollectionJson());


    if (m_undoStack.size() > 40)
        m_undoStack.removeFirst();
}

// Повтор отменённого действия (Ctrl+Shift+Z)
void MainWindow::redoLastAction()
{
    if (m_redoStack.isEmpty())
        return;

    const QJsonObject next = m_redoStack.takeLast();

    m_undoStack.append(buildCollectionJson());

    if (m_undoStack.size() > 40)
        m_undoStack.removeFirst();

    restoreFromSnapshot(next);

}

void MainWindow::undoLastAction()
{
    // Пропускаем шаги, которые ничего не меняли
    const QJsonObject current = buildCollectionJson();

    while (!m_undoStack.isEmpty() && m_undoStack.last() == current)
        m_undoStack.removeLast();

    if (m_undoStack.isEmpty())
        return;


    const QJsonObject previous = m_undoStack.takeLast();

    // Текущее состояние — в стек повтора
    m_redoStack.append(buildCollectionJson());

    if (m_redoStack.size() > 40)
        m_redoStack.removeFirst();

    restoreFromSnapshot(previous);

}

// Полная перестройка интерфейса из состояния

// --- быстрая синхронизация категории (отмена/повтор) ---
namespace {

QString cardKeyOfWidget(const AnimeCardWidget *card)
{
    if (!card)
        return QString();

    // Сначала uid: он уникален даже у копий с одинаковым названием
    if (!card->uid().isEmpty())
        return QStringLiteral("u|") + card->uid();

    return QStringLiteral("c|%1|%2").arg(card->shikimoriId()).arg(card->russianName());
}

QString folderKeyOfWidget(const FolderCardWidget *folder)
{
    if (!folder)
        return QString();

    if (!folder->uid().isEmpty())
        return QStringLiteral("U|") + folder->uid();

    QStringList names;

    for (AnimeCardWidget *card : folder->cards())
        names << cardKeyOfWidget(card);

    names.sort();

    return QStringLiteral("f|%1|%2").arg(folder->name(), names.join(","));
}

QString itemKeyFromJson(const QJsonObject &obj)
{
    const QString uid = obj.value("uid").toString();

    if (!uid.isEmpty())
    {
        return (obj.value("type").toString() == "folder"
                    ? QStringLiteral("U|") : QStringLiteral("u|")) + uid;
    }

    if (obj.value("type").toString() == "folder")
    {
        QStringList names;

        for (QJsonValue value : obj.value("cards").toArray())
        {
            const QJsonObject card = value.toObject();
            names << QStringLiteral("c|%1|%2")
                         .arg(card.value("shikimoriId").toInt(0))
                         .arg(card.value("russianName").toString());
        }

        names.sort();
        return QStringLiteral("f|%1|%2").arg(obj.value("name").toString(), names.join(","));
    }

    return QStringLiteral("c|%1|%2")
        .arg(obj.value("shikimoriId").toInt(0))
        .arg(obj.value("russianName").toString());
}

} // namespace

void MainWindow::syncCategoryWithJson(CategoryWidget *cat,
                                      const QJsonArray &targetItems)
{
    if (!cat)
        return;

    QList<QWidget*> items;

    for (AnimeCardWidget *card : cat->directCards())
        items.append(card);

    for (FolderCardWidget *folder : cat->folders())
        items.append(folder);

    std::sort(items.begin(), items.end(), [cat](QWidget *a, QWidget *b) {
        return cat->widgetIndex(a) < cat->widgetIndex(b);
    });

    QList<QString> currentKeys;

    for (QWidget *item : std::as_const(items))
    {
        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
            currentKeys.append(cardKeyOfWidget(card));
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
            currentKeys.append(folderKeyOfWidget(folder));
    }

    QList<QString> targetKeys;
    QList<QJsonObject> targetObjects;

    for (const QJsonValue &value : std::as_const(targetItems))
    {
        const QJsonObject obj = value.toObject();
        targetKeys.append(itemKeyFromJson(obj));
        targetObjects.append(obj);
    }

    // ---------- Состав тот же, но порядок другой (перенос карточки) ----------
    // Иначе алгоритм «добавить недостающее на место» создал бы дубликат:
    // карточка ведь есть в категории, только не на своей позиции
    {
        QList<QString> sortedCurrent = currentKeys;
        QList<QString> sortedTarget = targetKeys;
        sortedCurrent.sort();
        sortedTarget.sort();

        if (sortedCurrent == sortedTarget && currentKeys != targetKeys)
        {
            QList<QWidget*> all = items;

            for (QWidget *item : std::as_const(all))
            {
                cat->forgetMultiSelected(item);

                if (auto *card = qobject_cast<AnimeCardWidget*>(item))
                    cat->takeCard(card);
                else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
                    cat->takeFolder(folder);

                item->hide();

                QPointer<QWidget> guard(item);

                QTimer::singleShot(0, this, [guard]() {
                    if (guard)
                        guard->deleteLater();
                });
            }

            for (int i = 0; i < targetObjects.size(); ++i)
                pasteItemsInto(cat, QJsonArray{ targetObjects.at(i) }, i);

            cat->relayout();
            return;
        }
    }

    QHash<QString, int> allowed;

    for (const QString &key : std::as_const(targetKeys))
        allowed[key] += 1;

    QList<QWidget*> toDelete;

    for (int i = currentKeys.size() - 1; i >= 0; --i)
    {
        const QString key = currentKeys.at(i);

        if (allowed.value(key) > 0)
        {
            allowed[key] -= 1;
            continue;
        }

        QWidget *item = items.at(i);

        cat->forgetMultiSelected(item);

        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
            cat->takeCard(card);
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
            cat->takeFolder(folder);

        item->hide();
        toDelete.append(item);

        currentKeys.removeAt(i);
        items.removeAt(i);
    }

    for (int i = 0; i < targetKeys.size(); ++i)
    {
        const QString key = targetKeys.at(i);

        if (i < currentKeys.size() && currentKeys.at(i) == key)
            continue;

        pasteItemsInto(cat, QJsonArray{ targetObjects.at(i) }, i);
        currentKeys.insert(i, key);
    }

    // Удаляем отложенно и без повторов: одна и та же карточка могла
    // попасть в список дважды при дублирующихся ключах
    QSet<QWidget*> unique;

    for (QWidget *item : std::as_const(toDelete))
    {
        if (!item || unique.contains(item))
            continue;

        unique.insert(item);

        QPointer<QWidget> guard(item);

        QTimer::singleShot(0, this, [guard]() {
            if (guard)
                guard->deleteLater();
        });
    }

    cat->relayout();
}

void MainWindow::restoreFromSnapshot(const QJsonObject &root)
{
    const QJsonArray targetLists = root.value("lists").toArray();

    if (targetLists.isEmpty())
        return;

    m_restoring = true;
    m_syncTargetList = nullptr;
    m_pendingLists.clear();

    // Пока перестраиваем — не перерисовываем окно и не проигрываем
    // анимации: иначе карточки моргают (появление с fade, сдвиги и т.п.)
    const bool updatesWereEnabled = updatesEnabled();
    setUpdatesEnabled(false);

    const bool animationsWereEnabled = Anim::enabled();
    Anim::setEnabled(false);

    // ---------- Что изменилось ----------
    const QJsonArray currentLists = buildCollectionJson().value("lists").toArray();

    // Запоминаем, в каком списке находимся и куда прокручены
    AnimeListView *currentView =
        qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    ListEntry *currentEntry =
        currentView ? findEntryByView(currentView) : nullptr;

    const QString stayInList = currentEntry ? currentEntry->name : QString();
    const int stayScroll = currentView ? currentView->scrollPosition() : 0;

    int listsScroll = 0;

    if (m_listsScroll && m_listsScroll->verticalScrollBar())
        listsScroll = m_listsScroll->verticalScrollBar()->value();

    QString restoredListName;

    auto listJson = [](const QJsonArray &lists, const QString &name) {
        for (QJsonValue lv : lists)
            if (lv.toObject().value("name").toString() == name)
                return lv.toObject();

        return QJsonObject();
    };

    // ---------- Убираем списки, которых не было в снимке ----------
    for (int i = m_lists.size() - 1; i >= 0; --i)
    {
        const QString name = m_lists.at(i).name;

        if (!listJson(targetLists, name).isEmpty())
            continue;

        ListEntry entry = m_lists.takeAt(i);

        if (entry.button)
        {
            m_listsLayout->removeWidget(entry.button);
            entry.button->hide();
            entry.button->deleteLater();

            m_listsLayout->invalidate();
            m_listsLayout->activate();
        }

        if (entry.view)
        {
            m_listStack->removeWidget(entry.view);
            entry.view->deleteLater();
        }
    }

    // ---------- Добавляем новые и перезаполняем изменившиеся ----------
    for (QJsonValue lv : targetLists)
    {
        const QJsonObject listObj = lv.toObject();
        const QString name = listObj.value("name").toString();

        ListEntry *entry = findEntryByName(name);

        if (!entry)
        {
            addList(name);
            entry = findEntryByName(name);

            if (!entry)
                continue;

            // Список вернулся после отмены удаления — запомним его,
            // чтобы переключиться на него
            restoredListName = name;
        }

        const QJsonObject current = listJson(currentLists, name);

        if (current == listObj)
            continue;   // этот список не менялся — не трогаем вовсе

        QWidget *viewWidget = entry->view;

        if (viewWidget)
            viewWidget->setUpdatesEnabled(false);


        const bool wasLoading = m_loading;
        m_loading = true;

        // Поэлементная синхронизация: меняем только отличающиеся
        // карточки — отмена занимает десятки миллисекунд
        const QJsonArray targetCats = listObj.value("categories").toArray();

        // Убираем категории, которых нет в снимке
        for (CategoryWidget *cat : entry->view->categories())
        {
            bool found = false;

            for (const QJsonValue &cv : std::as_const(targetCats))
            {
                if (cv.toObject().value("name").toString() == cat->name())
                {
                    found = true;
                    break;
                }
            }

            if (!found)
                entry->view->removeCategory(cat);
        }

        for (const QJsonValue &cv : std::as_const(targetCats))
        {
            const QJsonObject catObj = cv.toObject();

            CategoryWidget *cat =
                entry->view->categoryByName(catObj.value("name").toString());

            if (!cat)
                cat = entry->view->addCategory(catObj.value("name").toString());

            if (!cat)
                continue;

            syncCategoryWithJson(cat, catObj.value("items").toArray());
            cat->setShowCount(catObj.value("showCount").toBool(true));
        }

        m_loading = wasLoading;

        entry->showCount = listObj.value("showCount").toBool(true);

        if (entry->view)
            updateListCounter(entry->view);

        if (viewWidget)
        {
            viewWidget->setUpdatesEnabled(true);
            viewWidget->update();
        }



    }

    // ---------- Остаёмся в том же списке и на том же месте ----------
    ListEntry *target = nullptr;

    // Если только что вернули удалённый список — показываем его
    if (!restoredListName.isEmpty())
        target = findEntryByName(restoredListName);

    if (!target && !stayInList.isEmpty())
        target = findEntryByName(stayInList);

    if (!target && !m_lists.isEmpty())
        target = &m_lists.first();

    if (target)
    {
        switchToList(target->view);
        setActiveButton(target->button);

        if (target->view && stayScroll > 0)
        {
            AnimeListView *viewPtr = target->view;

            viewPtr->setScrollPosition(stayScroll);

            QTimer::singleShot(60, this, [viewPtr, stayScroll]() {
                if (viewPtr)
                    viewPtr->setScrollPosition(stayScroll);
            });
        }
    }

    if (m_listsScroll && m_listsScroll->verticalScrollBar())
        m_listsScroll->verticalScrollBar()->setValue(listsScroll);

    m_restoring = false;

    updateAllCounters();

    // Состояние после отмены совпадает со снимком — не сериализуем
    // коллекцию лишний раз (это заметная часть задержки)
    m_lastSnapshot = root;

    // Файл пишем отложенно (как обычное сохранение): запись целого
    // файла в кадре отмены — заметная часть задержки
    scheduleSave();

    // Включаем перерисовку обратно и показываем готовый результат
    Anim::setEnabled(animationsWereEnabled);

    setUpdatesEnabled(updatesWereEnabled);
    update();

    // Снимаем выделение: в нём могли остаться указатели на карточки,
    // которые отмена удалила (иначе следующий клик мышью падал)
    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (!e.view)
            continue;

        for (CategoryWidget *cat : e.view->categories())
            cat->cancelMultiSelection();
    }

    // Дожидаемся удаления виджетов, помеченных на удаление при отмене.
    // Иначе следующее действие (например Ctrl+V сразу после Ctrl+Z)
    // может застать их «полуживыми» и упасть
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// Виджет → JSON (карточка или папка со своими карточками)
QJsonObject MainWindow::itemToJson(QWidget *item) const
{
    if (auto *card = qobject_cast<AnimeCardWidget*>(item))
    {
        QJsonObject obj;
        obj["type"]           = "card";
        obj["shikimoriId"]    = card->shikimoriId();
        obj["name"]           = card->originalName();
        obj["russianName"]    = card->russianName();
        obj["episodes"]       = card->episodes();
        obj["airedEpisodes"]  = card->airedEpisodes();
        obj["shikimoriScore"] = card->shikimoriScore();
        obj["personalScore"]  = card->personalScore();

        QString posterPath = card->posterPath();

        if (!posterPath.isEmpty() && QDir::isAbsolutePath(posterPath))
            posterPath = QDir(dataDir()).relativeFilePath(posterPath);

        obj["posterPath"] = posterPath;
        obj["watchedDate"] = card->watchedDate();
        obj["uid"]         = card->uid();

        return obj;
    }

    if (auto *folder = qobject_cast<FolderCardWidget*>(item))
    {
        QJsonObject obj;
        obj["type"]          = "folder";
        obj["name"]          = folder->name();
        obj["open"]          = folder->isOpen();
        obj["titleExpanded"] = folder->titleExpanded();
        obj["uid"]           = folder->uid();

        QJsonArray inner;

        for (AnimeCardWidget *card : folder->cards())
            inner.append(itemToJson(card));

        obj["cards"] = inner;

        return obj;
    }

    return QJsonObject();
}

QJsonArray MainWindow::itemsToJson(const QList<QWidget*> &items) const
{
    QJsonArray result;

    for (QWidget *item : items)
    {
        const QJsonObject obj = itemToJson(item);

        if (!obj.isEmpty())
            result.append(obj);
    }

    return result;
}

// Что сейчас выделено в активном списке
QList<QWidget*> MainWindow::currentSelection() const
{
    QList<QWidget*> result;

    auto *view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    if (!view)
        return result;

    for (CategoryWidget *cat : view->categories())
        result += cat->multiSelection();

    return result;
}

// Что находится под курсором мыши (карточка или папка)
QWidget *MainWindow::itemUnderCursor() const
{
    QWidget *widget = QApplication::widgetAt(QCursor::pos());

    while (widget)
    {
        if (qobject_cast<AnimeCardWidget*>(widget)
            || qobject_cast<FolderCardWidget*>(widget))
        {
            return widget;
        }

        widget = widget->parentWidget();
    }

    return nullptr;
}

// Категория под курсором (и позиция внутри её тела)
CategoryWidget *MainWindow::categoryUnderCursor(QPoint *bodyPos) const
{
    QWidget *widget = QApplication::widgetAt(QCursor::pos());

    while (widget)
    {
        auto *cat = qobject_cast<CategoryWidget*>(widget);

        if (cat)
        {
            if (bodyPos)
            {
                QWidget *body = cat->bodyLayout()
                                    ? cat->bodyLayout()->parentWidget()
                                    : nullptr;

                *bodyPos = body ? body->mapFromGlobal(QCursor::pos())
                                : QPoint();
            }

            return cat;
        }

        widget = widget->parentWidget();
    }

    return nullptr;
}

// Куда вставлять: категория с выделением, иначе первая (или новая)
CategoryWidget *MainWindow::currentCategoryForPaste() const
{
    auto *view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    if (!view)
        return nullptr;

    for (CategoryWidget *cat : view->categories())
    {
        if (!cat->multiSelection().isEmpty())
            return cat;
    }

    if (view->categories().isEmpty())
        return view->addCategory(QStringLiteral("Разное"));

    return view->categories().first();
}

QString MainWindow::uniqueCategoryName(AnimeListView *view, const QString &base) const
{
    if (!view)
        return base;

    QString name = base;
    int n = 2;

    while (view->categoryByName(name))
        name = QString("%1 %2").arg(base).arg(n++);

    return name;
}

QString MainWindow::uniqueListName(const QString &base) const
{
    QString name = base;
    int n = 2;

    auto exists = [this](const QString &value) {
        for (const ListEntry &e : std::as_const(m_lists))
            if (e.name == value)
                return true;

        return false;
    };

    while (exists(name))
        name = QString("%1 %2").arg(base).arg(n++);

    return name;
}

void MainWindow::copySelection()
{
    QList<QWidget*> selection = currentSelection();

    // Ничего не выделено — копируем то, на что наведён курсор
    if (selection.isEmpty())
    {
        if (QWidget *under = itemUnderCursor())
            selection.append(under);
    }

    if (selection.isEmpty())
        return;

    m_clipItems    = itemsToJson(selection);
    m_clipCategory = QJsonObject();
    m_clipList     = QJsonObject();
    m_clipKind     = "items";
    m_clipCut      = false;
}

void MainWindow::cutSelection()
{
    beginUndoStep();

    QList<QWidget*> selection = currentSelection();

    if (selection.isEmpty())
    {
        if (QWidget *under = itemUnderCursor())
            selection.append(under);
    }

    if (selection.isEmpty())
        return;

    m_clipItems    = itemsToJson(selection);
    m_clipCategory = QJsonObject();
    m_clipList     = QJsonObject();
    m_clipKind     = "items";
    m_clipCut      = true;

    // Папки могут содержать карточки из выделения — такие карточки
    // не трогаем отдельно, иначе получим двойное удаление
    QList<QPointer<QWidget>> safe;

    for (QWidget *item : selection)
    {
        if (!item)
            continue;

        bool insideSelectedFolder = false;

        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
        {
            for (QWidget *other : std::as_const(selection))
            {
                auto *folder = qobject_cast<FolderCardWidget*>(other);

                if (folder && folder->cards().contains(card))
                {
                    insideSelectedFolder = true;
                    break;
                }
            }
        }

        if (!insideSelectedFolder)
            safe.append(QPointer<QWidget>(item));
    }

    // Убираем с экрана: при вставке они появятся уже копиями
    for (const QPointer<QWidget> &ptr : std::as_const(safe))
    {
        QWidget *item = ptr.data();

        if (!item)
            continue;

        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
        {
            for (ListEntry &e : m_lists)
            {
                bool done = false;

                for (CategoryWidget *cat : e.view->categories())
                {
                    for (FolderCardWidget *folder : cat->folders())
                    {
                        if (folder->cards().contains(card))
                        {
                            folder->removeCard(card);
                            done = true;
                            break;
                        }
                    }

                    if (done)
                        break;

                    if (cat->directCards().contains(card))
                    {
                        cat->removeCard(card);
                        done = true;
                        break;
                    }
                }

                if (done)
                    break;
            }
        }
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
        {
            for (ListEntry &e : m_lists)
            {
                bool done = false;

                for (CategoryWidget *cat : e.view->categories())
                {
                    if (cat->folders().contains(folder))
                    {
                        cat->removeFolder(folder);
                        done = true;
                        break;
                    }
                }

                if (done)
                    break;
            }
        }
    }

    // Убираем вырезанное из выделения: иначе в нём остаются
    // указатели на уже удалённые карточки
    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (!e.view)
            continue;

        for (CategoryWidget *cat : e.view->categories())
            for (QWidget *item : std::as_const(selection))
                cat->forgetMultiSelected(item);
    }

    saveCollection();
    updateAllCounters();
}

void MainWindow::copyCategoryToClipboard(CategoryWidget *cat)
{
    if (!cat)
        return;

    // Ищем список, которому принадлежит категория: у категории родитель —
    // внутренний контейнер списка, поэтому идём по всем спискам
    ListEntry *entry = nullptr;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (e.view && e.view->categories().contains(cat))
        {
            entry = const_cast<ListEntry*>(&e);
            break;
        }
    }

    if (!entry)
        return;

    for (QJsonValue lv : buildCollectionJson().value("lists").toArray())
    {
        const QJsonObject listObj = lv.toObject();

        if (listObj.value("name").toString() != entry->name)
            continue;

        for (QJsonValue cv : listObj.value("categories").toArray())
        {
            const QJsonObject catObj = cv.toObject();

            if (catObj.value("name").toString() != cat->name())
                continue;

            m_clipCategory = catObj;
            m_clipItems    = QJsonArray();
            m_clipList     = QJsonObject();
            m_clipKind     = "category";

            return;
        }
    }
}

void MainWindow::copyListToClipboard(AnimeListView *view)
{
    if (!view)
        return;

    ListEntry *entry = findEntryByView(view);

    if (!entry)
        return;

    const QJsonObject root = buildCollectionJson();

    for (QJsonValue lv : root.value("lists").toArray())
    {
        const QJsonObject listObj = lv.toObject();

        if (listObj.value("name").toString() != entry->name)
            continue;

        m_clipList     = listObj;
        m_clipItems    = QJsonArray();
        m_clipCategory = QJsonObject();
        m_clipKind     = "list";

        return;
    }
}

void MainWindow::pasteItemsInto(CategoryWidget *cat, const QJsonArray &items,
                               int index)
{
    if (!cat || items.isEmpty())
        return;

    beginUndoStep();

    int at = index;

    for (QJsonValue value : items)
    {
        const QJsonObject obj = value.toObject();

        if (obj.value("type").toString() == "folder")
        {
            auto *folder = new FolderCardWidget();
            folder->setName(obj.value("name").toString());
            folder->setUid(QUuid::createUuid().toString(QUuid::WithoutBraces));
            folder->setTitleExpanded(obj.value("titleExpanded").toBool(false));

            if (at >= 0)
                cat->insertFolderAt(folder, at++);
            else
                cat->addFolder(folder);

            connectFolderSignals(folder, cat);

            for (QJsonValue cardValue : obj.value("cards").toArray())
            {
                AnimeCardWidget *card = createCardFromJson(cardValue.toObject());

                if (!card)
                    continue;

                // Копия — отдельный объект, значит и uid у неё свой
                card->setUid(QUuid::createUuid().toString(QUuid::WithoutBraces));

                folder->addCard(card);
            }

            folder->setOpen(false, true);
        }
        else
        {
            AnimeCardWidget *card = createCardFromJson(obj);

            if (!card)
                continue;

            // Новый uid: иначе копия неотличима от оригинала
            card->setUid(QUuid::createUuid().toString(QUuid::WithoutBraces));

            if (at >= 0)
                cat->insertCard(card, at++);
            else
                cat->addCard(card);
        }
    }

    // Во время отмены сохранять на каждый элемент не нужно —
    // в конце restoreFromSnapshot сохранит один раз
    if (!m_restoring)
    {
        saveCollection();
        updateAllCounters();
    }
}

void MainWindow::pasteClipboard()
{
    // Отмена удаляет лишние карточки отложенно — дождёмся, чтобы
    // вставка не работала с «полуживыми» виджетами
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    auto *view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    // ---------- Категория ----------
    if (m_clipKind == "category")
    {
        if (!view)
            return;

        const QString name = uniqueCategoryName(
            view, m_clipCategory.value("name").toString());

        CategoryWidget *target = view->addCategory(name);

        if (target)
            pasteItemsInto(target, m_clipCategory.value("items").toArray(), -1);

        saveCollection();
        m_clipKind.clear();
        return;
    }

    // ---------- Список ----------
    if (m_clipKind == "list")
    {
        const QString name = uniqueListName(
            m_clipList.value("name").toString());

        addList(name);

        ListEntry *entry = findEntryByName(name);

        if (!entry)
            return;

        for (QJsonValue cv : m_clipList.value("categories").toArray())
        {
            const QJsonObject catObj = cv.toObject();

            CategoryWidget *target = entry->view->addCategory(
                catObj.value("name").toString());

            if (target)
                pasteItemsInto(target, catObj.value("items").toArray(), -1);
        }

        if (!m_lists.isEmpty())
        {
            switchToList(entry->view);
            setActiveButton(entry->button);
        }

        saveCollection();
        m_clipKind.clear();
        return;
    }

    // ---------- Карточки и папки ----------
    if (m_clipKind == "items")
    {
        // Куда вставляем: сначала смотрим на курсор
        QPoint bodyPos;
        CategoryWidget *cat = categoryUnderCursor(&bodyPos);

        int index = -1;

        if (cat)
        {
            index = cat->findInsertIndex(bodyPos);
        }
        else
        {
            cat = currentCategoryForPaste();
        }

        if (!cat)
            return;

        pasteItemsInto(cat, m_clipItems, index);

        // Буфер не очищаем: после вырезания и вставки можно вставить
        // ещё раз (и Ctrl+V после отмены работает предсказуемо)
        m_clipCut = false;
    }
}

// Удаление по Delete: выделенное, иначе элемент под курсором
void MainWindow::deleteSelectionOrCursor()
{
    QList<QWidget*> items = currentSelection();

    if (items.isEmpty())
    {
        if (QWidget *under = itemUnderCursor())
            items.append(under);
    }

    if (items.isEmpty())
        return;

    beginUndoStep();

    for (QWidget *item : items)
    {
        if (!item)
            continue;

        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
        {
            bool done = false;

            for (const ListEntry &e : std::as_const(m_lists))
            {
                for (CategoryWidget *cat : e.view->categories())
                {
                    for (FolderCardWidget *folder : cat->folders())
                    {
                        if (folder->cards().contains(card))
                        {
                            folder->removeCard(card);
                            done = true;
                            break;
                        }
                    }

                    if (done)
                        break;

                    if (cat->directCards().contains(card))
                    {
                        cat->removeCard(card);
                        done = true;
                        break;
                    }
                }

                if (done)
                    break;
            }
        }
        else if (auto *folder = qobject_cast<FolderCardWidget*>(item))
        {
            for (const ListEntry &e : std::as_const(m_lists))
            {
                bool done = false;

                for (CategoryWidget *cat : e.view->categories())
                {
                    if (cat->folders().contains(folder))
                    {
                        cat->removeFolder(folder);
                        done = true;
                        break;
                    }
                }

                if (done)
                    break;
            }
        }
    }

    saveCollection();
    updateAllCounters();
    // Снимаем выделение с удалённых элементов
    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (!e.view)
            continue;

        for (CategoryWidget *cat : e.view->categories())
            cat->cancelMultiSelection();
    }

}
