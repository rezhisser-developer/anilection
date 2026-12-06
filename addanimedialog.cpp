#include "addanimedialog.h"
#include "theme.h"

#include <QApplication>
#include <QDataStream>
#include <QEventLoop>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPushButton>
#include <QSize>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QPersistentModelIndex>
#include <utility>

// ============================================================
// Конструктор
// ============================================================

AddAnimeDialog::AddAnimeDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Добавить аниме");
    resize(700, 600);

    // Применяем тему ко всему диалогу
    setStyleSheet(
        Theme::dialogStyle()
        + Theme::lineEditStyle()
        + Theme::listWidgetStyle()
        + Theme::dialogButtonStyle()
        );

    // ---------- Поле поиска ----------
    searchEdit = new QLineEdit(this);
    searchEdit->setPlaceholderText("Введите название аниме...");

    searchButton = new QPushButton("Поиск", this);

    // ---------- Список результатов ----------
    resultsList = new QListWidget(this);
    resultsList->setIconSize(QSize(70, 100));
    resultsList->setSpacing(5);

    // ---------- Кнопка добавления ----------
    addButton = new QPushButton("Добавить выбранное", this);
    addButton->setEnabled(false);

    // ---------- Заголовок ----------
    QLabel *titleLabel = new QLabel("Поиск аниме на Shikimori", this);
    titleLabel->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary())
            .arg(Theme::Size::FontXL)
        );

    // ---------- Layout ----------
    QHBoxLayout *searchLayout = new QHBoxLayout();
    searchLayout->addWidget(searchEdit);
    searchLayout->addWidget(searchButton);

    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->addWidget(titleLabel);
    mainLayout->addLayout(searchLayout);
    mainLayout->addWidget(resultsList);
    mainLayout->addWidget(addButton);

    // ---------- Network ----------
    networkManager = new QNetworkAccessManager(this);

    // ---------- Debounce-таймер ----------
    searchDebounce = new QTimer(this);
    searchDebounce->setSingleShot(true);
    searchDebounce->setInterval(400);

    connect(searchDebounce, &QTimer::timeout,
            this, &AddAnimeDialog::searchAnime);

    // ---------- Сигналы ----------
    // Автопоиск при паузе в вводе
    connect(searchEdit, &QLineEdit::textChanged,
            this, [this](const QString &text) {
                if (text.trimmed().length() >= 2)
                    searchDebounce->start();
                else
                    searchDebounce->stop();
            });

    // Enter — принудительный поиск
    connect(searchEdit, &QLineEdit::returnPressed,
            this, [this]() {
                searchDebounce->stop();
                searchAnime();
            });

    // Кнопка — принудительный поиск
    connect(searchButton, &QPushButton::clicked,
            this, [this]() {
                searchDebounce->stop();
                searchAnime();
            });

    connect(resultsList, &QListWidget::itemSelectionChanged,
            this, [this]() {
                addButton->setEnabled(resultsList->currentItem() != nullptr);
            });

    connect(resultsList, &QListWidget::itemDoubleClicked,
            this, [this](QListWidgetItem *) {
                addSelectedAnime();
            });

    connect(addButton, &QPushButton::clicked,
            this, &AddAnimeDialog::addSelectedAnime);
}

// ============================================================
// Поиск через GraphQL
// ============================================================

void AddAnimeDialog::searchAnime()
{
    QString searchText = searchEdit->text().trimmed();

    if (searchText.isEmpty())
    {
        QMessageBox::information(this, "Поиск", "Введите название аниме.");
        return;
    }

    // Отменяем предыдущий поиск, если он ещё летит
    if (m_currentSearchReply)
    {
        m_currentSearchReply->disconnect();
        m_currentSearchReply->abort();
        m_currentSearchReply->deleteLater();
        m_currentSearchReply = nullptr;
    }

    resultsList->clear();
    addButton->setEnabled(false);

    // Экранируем ввод: кавычка или обратный слэш в названии иначе
    // ломают GraphQL-запрос (и запрос вернул бы мусор/ошибку)
    QString escapedSearch = searchText;
    escapedSearch.replace("\\", "\\\\");
    escapedSearch.replace("\"", "\\\"");

    // ---------- GraphQL запрос ----------
    QString query = QString(
                        "{"
                        "  animes(search: \"%1\", limit: 20, page: 1) {"
                        "    id"
                        "    name"
                        "    russian"
                        "    episodes"
                        "    score"
                        "    status"
                        "    poster {"
                        "      originalUrl"
                        "      mainUrl"
                        "    }"
                        "  }"
                        "}"
                        ).arg(escapedSearch);

    QJsonObject jsonBody;
    jsonBody["query"] = query;

    QJsonDocument doc(jsonBody);
    QByteArray requestBody = doc.toJson();

    QNetworkRequest request(QUrl("https://shikimori.io/api/graphql"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("User-Agent", "AnimeCollection/0.1");

    QNetworkReply *reply = networkManager->post(request, requestBody);

    m_currentSearchReply = reply;

    connect(reply, &QNetworkReply::finished,
            this, [this, reply]() {
                handleSearchReply(reply);
            });
}

// ============================================================
// Обработка ответа
// ============================================================

void AddAnimeDialog::handleSearchReply(QNetworkReply *reply)
{
    // Устаревший запрос — игнорируем
    if (reply != m_currentSearchReply)
    {
        reply->deleteLater();
        return;
    }

    m_currentSearchReply = nullptr;

    // ---------- Ошибки сети ----------
    if (reply->error() != QNetworkReply::NoError)
    {
        int statusCode = reply->attribute(
                                  QNetworkRequest::HttpStatusCodeAttribute
                                  ).toInt();

        if (statusCode == 429)
        {
            QMessageBox::information(
                this, "Слишком часто",
                "Shikimori временно ограничил частоту запросов.\n"
                "Подождите 10–15 секунд и попробуйте снова."
                );
        }
        else
        {
            QMessageBox::warning(
                this, "Ошибка",
                "Не удалось получить данные от Shikimori.\n\n"
                    + reply->errorString()
                );
        }

        reply->deleteLater();
        return;
    }

    QByteArray data = reply->readAll();
    reply->deleteLater();

    // ---------- JSON ----------
    QJsonParseError jsonError;
    QJsonDocument document = QJsonDocument::fromJson(data, &jsonError);

    if (jsonError.error != QJsonParseError::NoError)
    {
        QMessageBox::warning(this, "Ошибка",
                             "Shikimori вернул некорректный JSON.");
        return;
    }

    QJsonObject root = document.object();

    // ---------- Ошибки GraphQL ----------
    if (root.contains("errors"))
    {
        QJsonValue errorsVal = root.value("errors");

        if (errorsVal.isArray())
        {
            QJsonArray errors = errorsVal.toArray();

            if (!errors.isEmpty())
            {
                QString errMsg = errors.first().toObject()
                .value("message").toString();

                QMessageBox::warning(
                    this, "Ошибка GraphQL",
                    "Shikimori API вернул ошибку:\n\n" + errMsg
                    );
                return;
            }
        }
    }

    QJsonObject dataObj = root.value("data").toObject();
    QJsonArray animeArray = dataObj.value("animes").toArray();

    if (animeArray.isEmpty())
    {
        QListWidgetItem *item = new QListWidgetItem("Ничего не найдено.");
        item->setFlags(Qt::NoItemFlags);
        resultsList->addItem(item);
        return;
    }

    // ---------- Проходим по всем аниме ----------
    for (const QJsonValue &value : std::as_const(animeArray))
    {
        if (!value.isObject())
            continue;

        QJsonObject anime = value.toObject();

        // ---------- Основные данные ----------
        int id = 0;
        {
            QJsonValue idVal = anime.value("id");
            if (idVal.isString())
                id = idVal.toString().toInt();
            else if (idVal.isDouble())
                id = idVal.toInt();
        }

        QString name        = anime.value("name").toString();
        QString russianName = anime.value("russian").toString();
        int episodes        = anime.value("episodes").toInt();

        double score = 0.0;
        {
            QJsonValue sv = anime.value("score");
            if (sv.isString())
                score = sv.toString().toDouble();
            else if (sv.isDouble())
                score = sv.toDouble();
        }

        QString status = anime.value("status").toString();

        // ---------- Постер ----------
        QString posterUrl;
        QJsonObject posterObj = anime.value("poster").toObject();
        posterUrl = posterObj.value("originalUrl").toString();

        if (posterUrl.isEmpty())
            posterUrl = posterObj.value("mainUrl").toString();

        if (!posterUrl.isEmpty() && posterUrl.startsWith("/"))
            posterUrl.prepend("https://shikimori.io");

        // ---------- Текст результата ----------
        QString displayText;

        if (!russianName.isEmpty())
        {
            displayText = russianName;
            if (!name.isEmpty() && name != russianName)
                displayText += "\n" + name;
        }
        else
        {
            displayText = name;
        }

        displayText += "\n";

        if (episodes > 0)
            displayText += QString("Эпизодов: %1").arg(episodes);
        else
            displayText += "Эпизодов: неизвестно";

        if (score > 0)
        {
            displayText += QString("    ★ %1")
                               .arg(QString::number(score, 'f', 2));
        }

        if (!status.isEmpty())
            displayText += QString("    %1").arg(status);

        // ---------- Создаём элемент ----------
        QListWidgetItem *item = new QListWidgetItem(displayText);
        item->setSizeHint(QSize(0, 115));

        item->setData(Qt::UserRole,     id);
        item->setData(Qt::UserRole + 1, name);
        item->setData(Qt::UserRole + 2, russianName);
        item->setData(Qt::UserRole + 3, episodes);
        item->setData(Qt::UserRole + 4, score);
        item->setData(Qt::UserRole + 5, posterUrl);

        resultsList->addItem(item);

        // ---------- Превью ----------
        if (posterUrl.isEmpty())
            continue;

        QNetworkRequest imageRequest{QUrl(posterUrl)};
        imageRequest.setHeader(
            QNetworkRequest::UserAgentHeader,
            "AnimeCollection/0.1"
            );

        QNetworkReply *imageReply = networkManager->get(imageRequest);

        QPointer<QListWidget> listPtr = resultsList;

        // Создаем безопасный индекс для элемента
        QPersistentModelIndex persistentIndex = resultsList->model()->index(resultsList->row(item), 0);

        connect(imageReply, &QNetworkReply::finished,
                this, [listPtr, imageReply, persistentIndex]() {
                    // Проверяем, что список еще существует и элемент не был удален
                    if (imageReply->error() == QNetworkReply::NoError
                        && listPtr
                        && persistentIndex.isValid())
                    {
                        QPixmap pixmap;

                        if (pixmap.loadFromData(imageReply->readAll()))
                        {
                            QPixmap scaled = pixmap.scaled(
                                listPtr->iconSize(),
                                Qt::KeepAspectRatio,
                                Qt::SmoothTransformation
                                );

                            // Получаем актуальный элемент по безопасному индексу
                            QListWidgetItem *currentItem = listPtr->item(persistentIndex.row());

                            if (currentItem)
                                currentItem->setIcon(QIcon(scaled));
                        }
                    }

                    imageReply->deleteLater();
                });
    }
}

// ============================================================
// Добавить выбранное аниме
// ============================================================

void AddAnimeDialog::addSelectedAnime()
{
    QListWidgetItem *item = resultsList->currentItem();

    if (!item)
        return;

    // Всегда качаем оригинал по URL — не берём сжатую иконку
    QPixmap poster;
    QByteArray posterData;
    QString posterUrl = item->data(Qt::UserRole + 5).toString();

    if (!posterUrl.isEmpty())
    {
        QNetworkRequest req{QUrl(posterUrl)};
        req.setHeader(
            QNetworkRequest::UserAgentHeader,
            "AnimeCollection/0.1"
            );

        QNetworkReply *reply = networkManager->get(req);

        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished,
                         &loop, &QEventLoop::quit);
        loop.exec();

        if (reply->error() == QNetworkReply::NoError)
        {
            // Байты отдаём наружу как есть, чтобы сохранить постер
            // в исходном формате без перекодирования
            posterData = reply->readAll();
            poster.loadFromData(posterData);
        }

        reply->deleteLater();
    }

    // ---------- Забираем данные ----------
    int id              = item->data(Qt::UserRole).toInt();
    QString name        = item->data(Qt::UserRole + 1).toString();
    QString russianName = item->data(Qt::UserRole + 2).toString();
    int episodes        = item->data(Qt::UserRole + 3).toInt();
    double score        = item->data(Qt::UserRole + 4).toDouble();

    // ---------- Отправляем наружу ----------
    // Окно не закрываем здесь: получатель сам решит, добавлять ли
    // карточку и закрывать ли поиск (например, если пользователь
    // отменил выбор категории, поиск должен остаться открытым)
    emit animeSelected(
        id,
        name,
        russianName,
        episodes,
        score,
        poster,
        posterUrl,
        posterData
        );
}