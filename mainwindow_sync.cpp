#include <QDateTime>
#include <QDate>
#include <QSettings>
#include <QSet>
#include "mainwindow.h"

#include "animecardwidget.h"
#include "animelistview.h"
#include "categorywidget.h"
#include "foldercardwidget.h"
#include "collectionstore.h"
#include "shikimoriauth.h"
#include "shikimorirates.h"

#include <QHash>
#include <QJsonArray>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QSet>

#include <functional>
#include <utility>

// ============================================================
// Синхронизация с Shikimori
// ============================================================

namespace
{

// Переносит оценки и прогресс из записи Shikimori в карточку.
// Нулевые значения не затирают то, что уже есть у пользователя.
bool applyRateToCard(const ShikimoriRate &rate, AnimeCardWidget *card)
{
    if (!card)
        return false;

    if (rate.personalScore > 0)
        card->setPersonalScore(rate.personalScore);

    if (rate.watchedEpisodes > 0)
        card->setAiredEpisodes(rate.watchedEpisodes);

    if (rate.shikimoriScore > 0)
        card->setShikimoriScore(rate.shikimoriScore);

    // Дата просмотра: берём её с Shikimori, только если ещё не задана —
    // ручную правку не перетираем. У Shikimori отдельного поля нет,
    // поэтому берём updatedAt (когда запись менялась), а если пусто —
    // createdAt
    bool dateFilled = false;

    if (card->watchedDate().isEmpty()
        && rate.status.startsWith(QLatin1String("complet")))
    {
        QString stamp = rate.updatedAt;

        if (stamp.isEmpty())
            stamp = rate.createdAt;

        const QDate date = QDateTime::fromString(stamp, Qt::ISODate).date();

        if (date.isValid())
        {
            card->setWatchedDate(date.toString("yyyy-MM-dd"));
            dateFilled = true;
        }
    }

    return dateFilled;
}

} // namespace

// ------------------------------------------------------------
// Какие статусы синхронизировать
// ------------------------------------------------------------

void MainWindow::loadSyncStatuses()
{
    QSettings settings;

    m_syncStatuses.clear();

    if (!settings.contains("settings/syncStatuses"))
    {
        // По умолчанию — все статусы
        for (const QString &key : { QStringLiteral("watching"),
                                    QStringLiteral("completed"),
                                    QStringLiteral("planned"),
                                    QStringLiteral("on_hold"),
                                    QStringLiteral("dropped") })
        {
            m_syncStatuses.insert(key);
        }

        return;
    }

    const QStringList stored =
        settings.value("settings/syncStatuses").toStringList();

    for (const QString &key : stored)
        m_syncStatuses.insert(key);
}

void MainWindow::saveSyncStatuses()
{
    QSettings settings;
    settings.setValue("settings/syncStatuses",
                      QStringList(m_syncStatuses.begin(), m_syncStatuses.end()));
}

bool MainWindow::isSyncStatusEnabled(const QString &status) const
{
    QString normalized = status;

    if (normalized == QLatin1String("rewatching"))
        normalized = QStringLiteral("watching");

    return m_syncStatuses.contains(normalized);
}

void MainWindow::syncWithShikimori()
{
    if (!m_auth || !m_auth->isAuthenticated())
    {
        QMessageBox::information(
            this, "Синхронизация",
            "Сначала войдите в Shikimori."
            );
        return;
    }

    if (m_syncInProgress)
        return;

    m_syncInProgress = true;
    m_syncTargetList = nullptr;   // глобальный режим

    setSyncBusy(true);

    m_auth->fetchUserAnimeList();
}

void MainWindow::syncCurrentListWithShikimori(AnimeListView *view)
{
    if (!view)
        return;

    if (!m_auth || !m_auth->isAuthenticated())
    {
        QMessageBox::information(
            this, "Синхронизация",
            "Сначала войдите в Shikimori."
            );
        return;
    }

    if (m_syncInProgress)
        return;

    m_syncInProgress = true;
    m_syncTargetList = view;

    setSyncBusy(true);

    m_auth->fetchUserAnimeList();
}

// ============================================================
// Состояние кнопок синхронизации
// ============================================================

void MainWindow::setSyncBusy(bool busy)
{
    const bool authorized = m_auth && m_auth->isAuthenticated();

    if (m_syncButton)
    {
        m_syncButton->setEnabled(!busy && authorized);
        m_syncButton->setText(busy
                                  ? "Синхронизация..."
                                  : "Синхронизировать");
    }

    if (m_syncListButton)
    {
        m_syncListButton->setEnabled(!busy);
        m_syncListButton->setText(busy
                                      ? "Синхронизация..."
                                      : "⟳  Синхронизировать список");
    }
}

// ============================================================
// Общий импорт новых записей
// ============================================================
//
// Куда именно положить карточку, решает вызывающая сторона:
// при полной синхронизации это списки по статусу, при
// синхронизации списка — категории внутри одного списка.

int MainWindow::importRates(
    const QList<ShikimoriRate> &rates,
    const std::function<CategoryWidget *(const ShikimoriRate &)> &categoryFor,
    const QString &progressText,
    const QString &windowTitle)
{
    if (rates.isEmpty())
        return 0;

    QProgressDialog progress(progressText, "Отмена",
                             0, rates.size(), this);
    progress.setWindowTitle(windowTitle);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);

    int imported = 0;

    for (int i = 0; i < rates.size(); ++i)
    {
        if (progress.wasCanceled())
            break;

        const ShikimoriRate &rate = rates.at(i);

        CategoryWidget *targetCat = categoryFor ? categoryFor(rate) : nullptr;

        if (!targetCat)
        {
            progress.setValue(i + 1);
            continue;
        }

        QString posterPath;

        const QPixmap poster = CollectionStore::loadOrDownloadPoster(
            m_network, rate.animeId, rate.posterUrl, &posterPath
            );

        auto *card = new AnimeCardWidget();
        card->setData(rate.animeId, poster, rate.name, rate.russianName,
                      rate.episodes, rate.watchedEpisodes,
                      rate.shikimoriScore, rate.personalScore,
                      posterPath);

        // Дата просмотра для просмотренных
        if (rate.status.startsWith(QLatin1String("complet")))
        {
            QString stamp = rate.updatedAt;

            if (stamp.isEmpty())
                stamp = rate.createdAt;

            const QDate date = QDateTime::fromString(stamp, Qt::ISODate).date();

            if (date.isValid())
                card->setWatchedDate(date.toString("yyyy-MM-dd"));
        }

        targetCat->addCard(card);
        connectCardSignals(card);

        ++imported;
        progress.setValue(i + 1);
    }

    return imported;
}

// ============================================================
// Полная синхронизация: обновляем всё, новое раскладываем
// по спискам согласно статусу
// ============================================================

void MainWindow::applyShikimoriRates(const QJsonArray &rates)
{
    m_syncInProgress = false;
    m_syncTargetList = nullptr;

    setSyncBusy(false);

    // ---------- 1. Разбираем записи ----------
    QHash<int, ShikimoriRate> rateById = ShikimoriRates::parse(rates);

    // Оставляем только выбранные статусы
    for (auto it = rateById.begin(); it != rateById.end(); )
    {
        if (isSyncStatusEnabled(it.value().status))
            ++it;
        else
            it = rateById.erase(it);
    }

    // ---------- 2. Гарантируем наличие всех списков ----------
    // addList() может перевыделить m_lists, поэтому сначала создаём
    // недостающие списки, а указатели берём уже потом, по имени
    for (const QString &name : { QStringLiteral("Смотрю"),
                                 QStringLiteral("Просмотрено"),
                                 QStringLiteral("Планирую"),
                                 QStringLiteral("Отложено"),
                                 QStringLiteral("Брошено") })
    {
        if (!findEntryByName(name))
            addList(name);
    }

    // ---------- 3. Обновляем существующие карточки ----------
    QSet<int> updatedIds;
    int datesFilled = 0;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        for (CategoryWidget *cat : e.view->categories())
        {
            // Все карточки категории, включая лежащие в папках
            QList<AnimeCardWidget*> allCards = cat->directCards();

            for (FolderCardWidget *folder : cat->folders())
                allCards += folder->cards();

            for (AnimeCardWidget *card : allCards)
            {
                if (card->shikimoriId() <= 0)
                    continue;

                const auto it = rateById.constFind(card->shikimoriId());

                if (it == rateById.constEnd())
                    continue;

                if (applyRateToCard(it.value(), card))
                    ++datesFilled;

                updatedIds.insert(it.key());
            }
        }
    }

    // ---------- 4. Что нужно добавить ----------
    QList<ShikimoriRate> toAdd;

    for (auto it = rateById.constBegin(); it != rateById.constEnd(); ++it)
    {
        if (!updatedIds.contains(it.key()))
            toAdd.append(it.value());
    }

    if (toAdd.isEmpty())
    {
        saveCollection();
        updateAllCounters();

        QMessageBox::information(this, "Синхронизация завершена",
                                 QString("Все аниме уже в приложении.\n"
                                         "Обновлено карточек: %1\n"
                                         "Даты просмотра заполнены: %2")
                                     .arg(updatedIds.size())
                                     .arg(datesFilled));

        return;
    }

    // ---------- 5. Импорт ----------
    const auto categoryFor =
        [this](const ShikimoriRate &rate) -> CategoryWidget *
    {
        QString listName = ShikimoriRates::listNameForStatus(rate.status);

        if (listName.isEmpty())
            listName = QStringLiteral("Планирую");

        ListEntry *targetList = findEntryByName(listName);

        if (!targetList)
            return nullptr;

        CategoryWidget *cat =
            targetList->view->categoryByName("Импорт из Shikimori");

        if (!cat)
            cat = targetList->view->addCategory("Импорт из Shikimori");

        return cat;
    };

    const int imported = importRates(toAdd, categoryFor,
                                     "Импорт аниме с Shikimori...",
                                     "Импорт");

    saveCollection();
    updateAllCounters();

    QMessageBox::information(this, "Импорт завершён",
                             QString("Обновлено карточек: %1\n"
                                     "Импортировано новых: %2")
                                 .arg(updatedIds.size())
                                 .arg(imported));
}

// ============================================================
// Синхронизация одного списка: обновляем его карточки,
// новое раскладываем по категориям согласно статусу
// ============================================================

void MainWindow::applyShikimoriRatesToList(const QJsonArray &rates,
                                           AnimeListView *view)
{
    m_syncInProgress = false;

    setSyncBusy(false);

    if (!view)
        return;

    // ---------- 1. Разбираем записи ----------
    QHash<int, ShikimoriRate> rateById = ShikimoriRates::parse(rates);

    // Оставляем только выбранные статусы
    for (auto it = rateById.begin(); it != rateById.end(); )
    {
        if (isSyncStatusEnabled(it.value().status))
            ++it;
        else
            it = rateById.erase(it);
    }

    // ---------- 2. Карточки, которые уже есть в списке ----------
    QHash<int, AnimeCardWidget *> existingCards;

    for (CategoryWidget *cat : view->categories())
    {
        QList<AnimeCardWidget*> allCards = cat->directCards();

        for (FolderCardWidget *folder : cat->folders())
            allCards += folder->cards();

        for (AnimeCardWidget *card : allCards)
        {
            if (card->shikimoriId() > 0)
                existingCards.insert(card->shikimoriId(), card);
        }
    }

    // ---------- 3. Обновляем существующие ----------
    int updated = 0;

    for (auto it = existingCards.begin(); it != existingCards.end(); ++it)
    {
        const auto rateIt = rateById.constFind(it.key());

        if (rateIt == rateById.constEnd())
            continue;

        applyRateToCard(rateIt.value(), it.value());
        ++updated;
    }

    // ---------- 4. Что нужно добавить ----------
    QList<ShikimoriRate> toAdd;

    for (auto it = rateById.constBegin(); it != rateById.constEnd(); ++it)
    {
        if (!existingCards.contains(it.key()))
            toAdd.append(it.value());
    }

    if (toAdd.isEmpty())
    {
        saveCollection();
        updateAllCounters();

        QMessageBox::information(this, "Синхронизация списка",
                                 QString("Все аниме уже в этом списке.\n"
                                         "Обновлено карточек: %1")
                                     .arg(updated));

        return;
    }

    // ---------- 5. Импорт ----------
    const auto categoryFor =
        [view](const ShikimoriRate &rate) -> CategoryWidget *
    {
        QString categoryName = ShikimoriRates::listNameForStatus(rate.status);

        if (categoryName.isEmpty())
            categoryName = QStringLiteral("Разное");

        CategoryWidget *cat = view->categoryByName(categoryName);

        if (!cat)
            cat = view->addCategory(categoryName);

        return cat;
    };

    const int imported = importRates(toAdd, categoryFor,
                                     "Импорт в список...",
                                     "Синхронизация списка");

    saveCollection();
    updateAllCounters();

    QMessageBox::information(this, "Синхронизация списка завершена",
                             QString("Обновлено карточек: %1\n"
                                     "Импортировано новых: %2")
                                 .arg(updated)
                                 .arg(imported));
}
