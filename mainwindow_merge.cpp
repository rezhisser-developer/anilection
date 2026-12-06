#include "mainwindow.h"

#include "animecardwidget.h"
#include "animations.h"
#include "animelistview.h"
#include "categorywidget.h"
#include "flowlayout.h"
#include "foldercardwidget.h"
#include "shikimoriinfo.h"
#include "theme.h"
#include <memory>
#include <QComboBox>

#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QVBoxLayout>

#include <functional>

#include <algorithm>

namespace
{

// «Атака титанов: Сезон 2» → «Атака титанов»
// Срезаем только хвосты вида «сезон 2», «часть 2», «OVA» —
// если после этого от названия что-то осмысленное осталось
QString franchiseName(const QString &name)
{
    static const QRegularExpression patterns[] = {
        QRegularExpression(QStringLiteral("\\s*,?\\s*сезон\\s*\\d+$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*,?\\s*season\\s*\\d+$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*\\d+-?\\s*(?:й|ый|ий)?\\s*сезон$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*,?\\s*часть\\s*\\d+$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*,?\\s*part\\s*\\d+$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*\\(?\\s*ova\\s*\\)?$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*\\(?\\s*спешл\\w*\\s*\\)?$"),
                           QRegularExpression::CaseInsensitiveOption),
        QRegularExpression(QStringLiteral("\\s*\\(?\\s*спецвыпуск\\w*\\s*\\)?$"),
                           QRegularExpression::CaseInsensitiveOption),
        // «Необъятный океан 2» → «Необъятный океан»
        // (только если перед числом есть пробел — «86» не трогаем)
        QRegularExpression(QStringLiteral("\\s+\\d+$")),
    };

    QString result = name.trimmed();

    for (const QRegularExpression &regex : patterns)
    {
        const QString before = result;
        QString cleaned = before;
        cleaned.remove(regex);
        cleaned = cleaned.trimmed();

        if (cleaned != before && cleaned.length() >= 3)
            result = cleaned;
    }

    return result;
}

} // namespace

// ============================================================
// Объединение связанных аниме в папки
// ============================================================
//
// Связи берём у Shikimori (поле related), уже сохранённые в кэше
// animeInfo. Внутри каждой категории карточки связываются в граф,
// ищутся группы из двух и более карточек — для каждой создаётся
// одна папка с названием по самому раннему тайтлу.

void MainWindow::showMergeFoldersDialog(AnimeListView *view)
{
    if (!view)
        return;

    QDialog dialog(this);
    dialog.setWindowTitle("Объединить связанные в папки");
    dialog.setModal(true);
    dialog.setStyleSheet(Theme::dialogStyle());
    dialog.setFixedWidth(540);

    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(24, 20, 24, 18);
    layout->setSpacing(12);

    auto *title = new QLabel("Объединить связанные аниме в папки", &dialog);
    title->setWordWrap(true);
    title->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontL)));

    layout->addWidget(title);

    // ---------- Где объединять ----------
    auto *scopeTitle = new QLabel("Где объединять:", &dialog);
    scopeTitle->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontM)));

    auto *scopeCombo = new QComboBox(&dialog);
    scopeCombo->setStyleSheet(Theme::comboBoxStyle());

    // Пункты — все списки, плюс глобальный режим.
    // По умолчанию выбран тот список, который открыт сейчас.
    int currentListIndex = -1;

    for (int i = 0; i < m_lists.size(); ++i)
    {
        scopeCombo->addItem(m_lists.at(i).name, QVariant::fromValue(100 + i));

        if (m_lists.at(i).view == view)
            currentListIndex = i;
    }

    scopeCombo->insertSeparator(scopeCombo->count());

    scopeCombo->addItem("Во всех списках (глобально)",
                        QVariant::fromValue(1));

    if (currentListIndex >= 0)
        scopeCombo->setCurrentIndex(currentListIndex);
    else if (scopeCombo->count() > 0)
        scopeCombo->setCurrentIndex(0);

    layout->addWidget(scopeTitle);
    layout->addWidget(scopeCombo);

    // ---------- Категория конкретного списка ----------
    auto *categoryTitle = new QLabel("Категория:", &dialog);
    categoryTitle->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontM)));

    auto *categoryCombo = new QComboBox(&dialog);
    categoryCombo->setStyleSheet(Theme::comboBoxStyle());
    categoryTitle->hide();
    categoryCombo->hide();

    layout->addWidget(categoryTitle);
    layout->addWidget(categoryCombo);

    auto refillCategories = [this, scopeCombo, categoryCombo,
                             categoryTitle](int index) {
        categoryCombo->clear();
        categoryCombo->addItem("Во всех категориях этого списка");

        const QVariant data = scopeCombo->itemData(index);
        const int value = data.toInt();

        if (value < 100)
        {
            categoryTitle->hide();
            categoryCombo->hide();
            return;
        }

        const int listIndex = value - 100;

        if (listIndex < 0 || listIndex >= m_lists.size())
        {
            categoryTitle->hide();
            categoryCombo->hide();
            return;
        }

        for (CategoryWidget *cat : m_lists.at(listIndex).view->categories())
            categoryCombo->addItem(cat->name());

        categoryTitle->show();
        categoryCombo->show();
    };

    connect(scopeCombo, &QComboBox::currentIndexChanged, &dialog,
            [refillCategories](int index) { refillCategories(index); });

    refillCategories(scopeCombo->currentIndex());

    auto *text = new QLabel(&dialog);
    text->setWordWrap(true);
    text->setText(
        "Приложение посмотрит связи с Shikimori и соберёт сезоны, OVA и "
        "фильмы одного тайтла в одну папку.\n\n"
        "• Работает внутри каждой категории выбранного списка;\n"
        "• папка называется по самому раннему тайтлу группы "
        "(«Аниме», а не «Аниме: сезон 2»);\n"
        "• папки для одиночных аниме не создаются;\n"
        "• карточки, которые уже лежат в папках, не трогаются;\n"
        "• если подходящая папка уже есть, второй не появится."
        );

    text->setStyleSheet(
        QString("color: %1; font-size: %2px;")
            .arg(Theme::Color::TextSecondary(),
                 QString::number(Theme::Size::FontM)));

    layout->addWidget(text);

    auto *buttons = new QHBoxLayout();
    buttons->setSpacing(10);
    buttons->addStretch();

    auto *closeButton = new QPushButton("Закрыть", &dialog);
    closeButton->setFixedHeight(36);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setStyleSheet(Theme::dialogButtonStyle());
    closeButton->setAutoDefault(false);

    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);

    auto *mergeButton = new QPushButton("Объединить", &dialog);
    mergeButton->setFixedHeight(36);
    mergeButton->setCursor(Qt::PointingHandCursor);
    mergeButton->setStyleSheet(Theme::primaryButtonStyle());
    mergeButton->setDefault(true);

    connect(mergeButton, &QPushButton::clicked, &dialog, &QDialog::accept);

    buttons->addWidget(mergeButton);
    buttons->addWidget(closeButton);

    layout->addLayout(buttons);

    Anim::showDialog(&dialog);

    if (dialog.result() != QDialog::Accepted)
        return;

    // ---------- Куда объединяем ----------
    const int scopeValue = scopeCombo->itemData(
                                scopeCombo->currentIndex()).toInt();

    const bool globalScope = (scopeValue == 1);

    AnimeListView *targetView = view;
    CategoryWidget *targetCategory = nullptr;

    if (scopeValue >= 100)
    {
        const int listIndex = scopeValue - 100;

        if (listIndex >= 0 && listIndex < m_lists.size())
            targetView = m_lists.at(listIndex).view;

        const int catIndex = categoryCombo->currentIndex();

        if (targetView && catIndex > 0
            && catIndex <= targetView->categories().size())
        {
            targetCategory = targetView->categories().at(catIndex - 1);
        }
    }

    if (!targetView)
        return;

    // Глобальное объединение затрагивает всё — предупреждаем
    if (globalScope)
    {
        QMessageBox ask(this);
        ask.setWindowTitle("Объединение во всех списках");
        ask.setIcon(QMessageBox::Question);
        ask.setText("Объединить связанные аниме во ВСЕХ списках?");
        ask.setInformativeText(
            "Приложение пройдёт по всем спискам и всем категориям и создаст\n"
            "папки для связанных тайтлов, где их ещё нет.\n\n"
            "Изменения затронут всю коллекцию — их можно отменить через Ctrl+Z.");

        QPushButton *yesButton = ask.addButton("Да", QMessageBox::YesRole);
        ask.addButton("Нет", QMessageBox::NoRole);
        ask.setDefaultButton(qobject_cast<QPushButton*>(
                                 ask.buttons().constLast()));

        ask.exec();

        if (ask.clickedButton() != yesButton)
            return;

        beginUndoStep();
    }

    // ---------- Данные с Shikimori могут быть ещё не загружены ----------
    QPointer<AnimeListView> guard(targetView);
    QPointer<CategoryWidget> categoryGuard(targetCategory);

    auto *progress = new QProgressDialog(
        QStringLiteral("Загрузка данных с Shikimori…"),
        QString(), 0, 0, this);

    progress->setWindowTitle("Объединение в папки");
    progress->setWindowModality(Qt::WindowModal);
    progress->setCancelButton(nullptr);
    progress->setMinimumDuration(0);
    progress->setMinimumWidth(360);
    progress->show();

    auto finish = [this, progress, globalScope](int created) {
        if (progress)
        {
            progress->close();
            progress->deleteLater();
        }

        if (created == 0)
        {
            QMessageBox::information(
                this, "Объединение в папки",
                globalScope
                    ? "Связанных аниме ни в одном списке не нашлось — "
                      "папки не создавались."
                    : "Связанных аниме в выбранном месте не нашлось — "
                      "папки не создавались.");
        }
        else
        {
            QMessageBox::information(
                this, "Объединение в папки",
                globalScope
                    ? QString("Готово. Создано папок: %1 (по всем спискам).")
                          .arg(created)
                    : QString("Готово. Создано папок: %1.").arg(created));
        }
    };

    if (globalScope)
    {
        // Подгружаем данные для всех списков по очереди, затем объединяем
        QPointer<QProgressDialog> progressGuard(progress);

        auto step = std::make_shared<std::function<void(int)>>();

        *step = [this, step, progressGuard, finish](int index) {
            if (!progressGuard || progressGuard->wasCanceled())
                return;

            if (index >= m_lists.size())
            {
                int total = 0;

                for (const ListEntry &e : std::as_const(m_lists))
                    total += mergeRelatedIntoFolders(e.view);

                finish(total);
                return;
            }

            AnimeListView *list = m_lists.at(index).view;

            ensureAnimeInfoForView(list, [this, step, index, list]() {
                (*step)(index + 1);
            });
        };

        (*step)(0);
        return;
    }

    ensureAnimeInfoForView(guard, [this, guard, categoryGuard, progress, finish]() {
        if (!guard)
        {
            finish(0);
            return;
        }

        const int created = mergeRelatedIntoFolders(guard == nullptr ? nullptr : guard,
                                                    categoryGuard);
        finish(created);
    });
}

int MainWindow::mergeRelatedIntoFolders(AnimeListView *view,
                                       CategoryWidget *onlyCategory)
{
    if (!view)
        return 0;

    int created = 0;

    for (CategoryWidget *cat : view->categories())
    {
        if (onlyCategory && cat != onlyCategory)
            continue;

        const QList<AnimeCardWidget*> cards = cat->directCards();

        // ---------- Ищем группы связанных карточек ----------
        QHash<int, int> parent;
        QSet<int> ids;

        for (AnimeCardWidget *card : cards)
        {
            if (card->shikimoriId() > 0)
                ids.insert(card->shikimoriId());
        }

        for (int id : std::as_const(ids))
            parent[id] = id;

        std::function<int(int)> findRoot = [&parent, &findRoot](int id) {
            auto it = parent.find(id);

            if (it == parent.end() || it.value() == id)
                return id;

            const int root = findRoot(it.value());
            parent[id] = root;

            return root;
        };

        for (int id : std::as_const(ids))
        {
            const ShikimoriAnimeInfo info = m_animeInfo.value(id);

            for (int related : info.relatedIds)
            {
                if (!ids.contains(related))
                    continue;

                const int a = findRoot(id);
                const int b = findRoot(related);

                if (a != b)
                    parent[a] = b;
            }
        }

        QHash<int, QList<AnimeCardWidget*>> groups;

        for (AnimeCardWidget *card : cards)
        {
            const int id = card->shikimoriId();

            if (id <= 0)
                continue;

            groups[findRoot(id)].append(card);
        }

        // ---------- Создаём папки ----------
        for (auto it = groups.begin(); it != groups.end(); ++it)
        {
            const QList<AnimeCardWidget*> group = it.value();

            if (group.size() < 2)
                continue;

            // Название — по самой ранней по дате выхода карточке
            AnimeCardWidget *earliest = group.first();
            QString earliestDate;

            for (AnimeCardWidget *card : group)
            {
                const QString date =
                    m_animeInfo.value(card->shikimoriId()).airedOn;

                if (date.isEmpty())
                    continue;

                if (earliestDate.isEmpty() || date < earliestDate)
                {
                    earliestDate = date;
                    earliest     = card;
                }
            }

            QString name = earliest->russianName().trimmed();

            if (name.isEmpty())
                name = earliest->originalName().trimmed();

            name = franchiseName(name);

            if (name.isEmpty())
                continue;

            // Такая папка уже есть в категории?
            bool exists = false;

            for (FolderCardWidget *folder : cat->folders())
            {
                if (folder->name().compare(name, Qt::CaseInsensitive) == 0)
                {
                    exists = true;
                    break;
                }
            }

            if (exists)
                continue;

            // Место папки — позиция первой карточки группы
            int index = -1;

            for (AnimeCardWidget *card : cards)
            {
                if (!group.contains(card))
                    continue;

                index = cat->widgetIndex(card);

                if (index >= 0)
                    break;
            }

            if (index < 0)
                index = cat->bodyLayout()->count();

            // Убираем карточки из категории
            for (AnimeCardWidget *card : group)
            {
                const int cardIndex = cat->widgetIndex(card);

                cat->takeCard(card);

                if (cardIndex >= 0 && cardIndex < index)
                    --index;
            }

            auto *folder = new FolderCardWidget();
            folder->setName(name);
            connectFolderSignals(folder, cat);

            cat->insertFolderAt(folder, qMax(0, index));

            for (AnimeCardWidget *card : group)
                folder->addCard(card);

            ++created;
        }
    }

    if (created > 0)
    {
        saveCollection();
        updateAllCounters();
        applyCurrentFilters();
    }

    return created;
}
