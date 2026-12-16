#include "mainwindow.h"
#include "animations.h"

#include "animecardwidget.h"
#include "animelistview.h"
#include "categorywidget.h"
#include "filterpanel.h"
#include "foldercardwidget.h"
#include "shikimoriinfo.h"
#include "theme.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QStackedWidget>
#include <QUrl>

#include <algorithm>

// ============================================================
// Фильтры карточек
// ============================================================
//
// Данные для фильтров (жанры, темы, студии, тип, статус, год)
// подгружаются с Shikimori пачками по 50 id и кэшируются в
// collection.json — дальше фильтрация работает без интернета.

// ------------------------------------------------------------
// Все карточки списка (включая лежащие в папках)
// ------------------------------------------------------------

QList<AnimeCardWidget*> MainWindow::allCardsOf(AnimeListView *view) const
{
    QList<AnimeCardWidget*> result;

    if (!view)
        return result;

    for (CategoryWidget *cat : view->categories())
    {
        for (AnimeCardWidget *card : cat->directCards())
            result.append(card);

        for (FolderCardWidget *folder : cat->folders())
        {
            for (AnimeCardWidget *inner : folder->cards())
                result.append(inner);
        }
    }

    return result;
}

// ------------------------------------------------------------
// Значения карточки для фильтров
// ------------------------------------------------------------

QHash<QString, QStringList> MainWindow::cardFilterValues(
    AnimeCardWidget *card) const
{
    QHash<QString, QStringList> values;

    if (!card)
        return values;

    const ShikimoriAnimeInfo info = m_animeInfo.value(card->shikimoriId());

    if (info.isEmpty())
        return values;

    values[QStringLiteral("genre")]  = info.genres;
    values[QStringLiteral("theme")]  = info.themes;
    values[QStringLiteral("studio")] = info.studios;

    values[QStringLiteral("kind")] =
        QStringList{ ShikimoriInfo::kindLabel(info.kind) };

    values[QStringLiteral("status")] =
        QStringList{ ShikimoriInfo::statusLabel(info.status) };

    values[QStringLiteral("year")] =
        QStringList{ ShikimoriInfo::yearFromAired(info.airedOn) };

    return values;
}

// ------------------------------------------------------------
// Фильтр текущего списка
// ------------------------------------------------------------

FilterState MainWindow::filterFor(AnimeListView *view)
{
    if (ListEntry *entry = findEntryByView(view))
        return entry->filter;

    return FilterState();
}

void MainWindow::applyCurrentFilters()
{
    applySearch(m_searchBox ? m_searchBox->text() : QString(),
                qobject_cast<AnimeListView*>(m_listStack->currentWidget()));
}

void MainWindow::updateFilterButton(AnimeListView *view)
{
    if (!m_filterButton)
        return;

    const int active = filterFor(view).activeCount();

    m_filterButton->setText(active > 0
                                ? QStringLiteral("Фильтр · %1").arg(active)
                                : QStringLiteral("Фильтр"));

    m_filterButton->setStyleSheet(active > 0
                                      ? Theme::withHoverProperty(Theme::primaryButtonStyle())
                                      : Theme::withHoverProperty(Theme::dialogButtonStyle()));
}

// ------------------------------------------------------------
// Панель фильтров
// ------------------------------------------------------------

void MainWindow::rebuildFilterPanel(AnimeListView *view)
{
    if (!m_filterPanel || !view)
        return;

    QSet<QString> genres;
    QSet<QString> themes;
    QSet<QString> studios;
    QSet<QString> kinds;
    QSet<QString> statuses;
    QSet<QString> years;

    int cardsWithInfo = 0;
    int cardsTotal    = 0;

    for (AnimeCardWidget *card : allCardsOf(view))
    {
        ++cardsTotal;

        const ShikimoriAnimeInfo info =
            m_animeInfo.value(card->shikimoriId());

        if (info.isEmpty())
            continue;

        ++cardsWithInfo;

        for (const QString &value : info.genres)
            genres.insert(value);

        for (const QString &value : info.themes)
            themes.insert(value);

        for (const QString &value : info.studios)
            studios.insert(value);

        const QString kind = ShikimoriInfo::kindLabel(info.kind);

        if (!kind.isEmpty())
            kinds.insert(kind);

        const QString status = ShikimoriInfo::statusLabel(info.status);

        if (!status.isEmpty())
            statuses.insert(status);

        const QString year = ShikimoriInfo::yearFromAired(info.airedOn);

        if (!year.isEmpty())
            years.insert(year);
    }

    auto sorted = [](const QSet<QString> &set) {
        QStringList list(set.begin(), set.end());
        list.sort(Qt::CaseInsensitive);

        return list;
    };

    QStringList yearList = sorted(years);
    std::reverse(yearList.begin(), yearList.end());

    QList<FilterFacet> facets;

    facets.append({ QStringLiteral("kind"),
                    QStringLiteral("ТИП"), sorted(kinds) });
    facets.append({ QStringLiteral("status"),
                    QStringLiteral("СТАТУС"), sorted(statuses) });
    facets.append({ QStringLiteral("year"),
                    QStringLiteral("ГОД"), yearList });
    facets.append({ QStringLiteral("genre"),
                    QStringLiteral("ЖАНРЫ"), sorted(genres) });
    facets.append({ QStringLiteral("theme"),
                    QStringLiteral("ТЕМЫ"), sorted(themes) });
    facets.append({ QStringLiteral("studio"),
                    QStringLiteral("СТУДИИ"), sorted(studios) });

    m_filterPanel->setFacets(facets);
    m_filterPanel->setState(filterFor(view));

    if (m_infoLoading)
    {
        m_filterPanel->setHintText(
            QStringLiteral("Загрузка данных с Shikimori… %1 из %2")
                .arg(cardsWithInfo).arg(cardsTotal));
    }
    else
    {
        m_filterPanel->setHintText(
            QStringLiteral("Клик — включить, повторный — исключить"));
    }
}

// Закрываем панель фильтров плавно (используется и кнопкой «Готово»,
// и «Сбросить», и переключателем)
void MainWindow::hideFilterPanelAnimated()
{
    if (!m_filterPanel || !m_filterPanel->isVisible())
        return;

    if (!Anim::enabled() || !m_filterAnim)
    {
        m_filterPanel->setGraphicsEffect(nullptr);
        m_filterPanel->hide();
        return;
    }

    m_filterClosing = true;

    const int minHeight = m_filterPanel->minimumHeight();
    m_filterPanel->setMinimumHeight(0);

    // Плавное закрытие: чуть медленнее и с мягкой кривой,
    // иначе схлопывание выглядит как рывок
    m_filterAnim->setEasing(QEasingCurve::InOutQuad);

    Anim::fadeWidget(m_filterPanel, 1.0, 0.0, 240);

    m_filterAnim->start(m_filterPanel->height(), 0, 240,
                        [this, minHeight]() {
        if (!m_filterPanel)
            return;

        m_filterPanel->hide();
        m_filterPanel->setMinimumHeight(minHeight);
        m_filterPanel->setGraphicsEffect(nullptr);
    });
}

void MainWindow::showFilterPanel()
{
    AnimeListView *view = qobject_cast<AnimeListView*>(
        m_listStack->currentWidget());

    if (!view || !m_filterPanel)
        return;

    // Кнопка работает как переключатель
    if (m_filterPanel->isVisible())
    {
        hideFilterPanelAnimated();
        return;
    }

    m_filterClosing = false;

    // Панель только что закрылась от этого же клика — не открываем снова
    if (m_filterPanel->wasJustHidden(300))
        return;

    // Сначала подтягиваем недостающие данные, панель показываем сразу
    ensureAnimeInfoForView(view);
    rebuildFilterPanel(view);

    const QPoint rowTopLeft = m_searchBox->mapTo(this, QPoint(0, 0));

    const int rowWidth = m_searchBox->width()
                         + m_filterButton->width() + 8;

    const int panelWidth  = 340;
    const int panelHeight = qBound(340, this->height() - 220, 620);

    int x = rowTopLeft.x() + rowWidth - panelWidth;
    int y = rowTopLeft.y() + m_searchBox->height() + 6;

    // Не выпускаем панель за пределы окна
    x = qMax(10, qMin(x, this->width() - panelWidth - 10));

    if (y + panelHeight > this->height() - 10)
        y = this->height() - panelHeight - 10;

    // Открываем плавно: высота растёт от нуля, содержимое проявляется
    if (!Anim::enabled() || !m_filterAnim)
    {
        m_filterPanel->setGraphicsEffect(nullptr);
        m_filterPanel->setGeometry(x, y, panelWidth, panelHeight);
        m_filterPanel->show();
        m_filterPanel->raise();
        return;
    }

    const int minHeight = m_filterPanel->minimumHeight();
    m_filterPanel->setMinimumHeight(0);

    m_filterPanel->setGeometry(x, y, panelWidth, 0);
    m_filterPanel->show();
    m_filterPanel->raise();

    if (m_filterAnim)
        m_filterAnim->setEasing(QEasingCurve::OutCubic);

    Anim::fadeWidget(m_filterPanel, 0.0, 1.0, 160);

    m_filterAnim->start(0, panelHeight, 160, [this, minHeight]() {
        if (!m_filterPanel)
            return;

        m_filterPanel->setMinimumHeight(minHeight);
    });
}

// ------------------------------------------------------------
// Догрузка данных с Shikimori
// ------------------------------------------------------------

void MainWindow::ensureAnimeInfoForView(AnimeListView *view,
                                        const std::function<void()> &onDone)
{
    if (!m_network || !view)
        return;

    // Данные уже грузятся — просто запомним, что делать после
    if (m_infoLoading)
    {
        m_infoCallback = onDone;
        return;
    }

    QList<int> missing;

    for (AnimeCardWidget *card : allCardsOf(view))
    {
        const int id = card->shikimoriId();

        if (id <= 0 || missing.contains(id))
            continue;

        // Старые записи кэша не содержат связей — перезагружаем
        if (!m_animeInfo.contains(id)
            || m_animeInfo.value(id).cacheVersion < 2)
        {
            missing.append(id);
        }
    }

    if (missing.isEmpty())
    {
        if (onDone)
            onDone();

        return;
    }

    m_infoCallback = onDone;
    m_infoLoading  = true;
    requestAnimeInfoBatch(view, missing, 0);
}

void MainWindow::requestAnimeInfoBatch(AnimeListView *view,
                                       const QList<int> &ids,
                                       int offset)
{
    const int batchSize = 50;

    QPointer<AnimeListView> viewGuard(view);

    if (!viewGuard || offset >= ids.size())
    {
        m_infoLoading = false;

        if (viewGuard)
        {
            saveCollection();
            rebuildFilterPanel(viewGuard);
            applyCurrentFilters();
        }

        // Кто-то ждал окончания загрузки
        if (m_infoCallback)
        {
            const std::function<void()> callback = m_infoCallback;
            m_infoCallback = nullptr;

            if (viewGuard)
                callback();
        }

        return;
    }

    const QList<int> chunk = ids.mid(offset, batchSize);

    QJsonObject body;
    body["query"] = ShikimoriInfo::batchQuery(chunk);

    QNetworkRequest request(QUrl("https://shikimori.io/api/graphql"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("User-Agent", "anilection/1.0");

    QNetworkReply *reply = m_network->post(
        request, QJsonDocument(body).toJson());

    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this,
            [this, viewGuard, ids, chunk, offset, reply]() {
        if (reply->error() == QNetworkReply::NoError)
        {
            const QJsonArray animes =
                QJsonDocument::fromJson(reply->readAll())
                    .object()
                    .value("data").toObject()
                    .value("animes").toArray();

            for (const QJsonValue &value : animes)
            {
                if (!value.isObject())
                    continue;

                const ShikimoriAnimeInfo info =
                    ShikimoriInfo::parse(value.toObject());

                if (info.id > 0)
                    m_animeInfo[info.id] = info;
            }
        }

        if (m_filterPanel && viewGuard)
        {
            const int loaded = qMin(offset + chunk.size(), ids.size());

            m_filterPanel->setHintText(
                QStringLiteral("Загрузка данных с Shikimori… %1 из %2")
                    .arg(loaded).arg(ids.size()));
        }

        requestAnimeInfoBatch(viewGuard, ids, offset + 50);
    });
}
