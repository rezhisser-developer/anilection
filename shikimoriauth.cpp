#include <QUuid>
#include <QTextStream>
#include <QFile>
#include <QDir>
#include "shikimoriauth.h"

#include <QDesktopServices>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <utility>

// ============================================================
// Конструктор
// ============================================================

ShikimoriAuth::ShikimoriAuth(QObject *parent)
    : QObject(parent)
{
    m_manager = new QNetworkAccessManager(this);

    // Чтобы запрос к API не мог «залипнуть» навсегда: если 30 секунд
    // нет данных — он прерывается, и мы показываем ошибку
    m_manager->setTransferTimeout(30000);

    loadTokens();

    // Таймер между страницами пагинации
    m_paginationTimer = new QTimer(this);
    m_paginationTimer->setSingleShot(true);

    connect(m_paginationTimer, &QTimer::timeout,
            this, [this]() {
                fetchRatesPage(m_nextPage);
            });
}

// ============================================================
// Данные приложения Shikimori
// ============================================================

void ShikimoriAuth::setClientCredentials(const QString &clientId,
                                         const QString &clientSecret)
{
    m_clientId     = clientId;
    m_clientSecret = clientSecret;
}

// ============================================================
// OAuth: шаг 1 — открыть браузер и получить код
// ============================================================

void ShikimoriAuth::startAuthFlow(const QString &clientId,
                                  const QString &clientSecret)
{
    setClientCredentials(clientId, clientSecret);

    // Новая авторизация — можно снова пробовать обновление при 401
    m_whoamiRetriedAfterRefresh = false;
    m_ratesRetriedAfterRefresh  = false;

    // Формируем URL для авторизации.
    // Домен — shikimori.io: именно он указан в официальной документации
    // (shikimori.io/oauth), и там же работает API. Если открывать
    // shikimori.one, браузер уходит на .io через редирект, сессионная
    // cookie теряется, и форма согласия падает с ошибкой CSRF.
    QUrl url("https://shikimori.io/oauth/authorize");
    QUrlQuery query;
    query.addQueryItem("client_id",     m_clientId);
    query.addQueryItem("redirect_uri",  m_redirectUri);
    query.addQueryItem("response_type", "code");
    query.addQueryItem("scope",         "user_rates");

    // Уникальный state на каждую попытку: адрес получается разным, поэтому
    // браузер/CDN не отдаёт закэшированную страницу согласия со старым
    // CSRF-токеном (иначе POST «Разрешить» падает с ошибкой CSRF)
    query.addQueryItem("state", QUuid::createUuid().toString(QUuid::WithoutBraces));

    url.setQuery(query);

    // Открываем страницу в браузере
    QDesktopServices::openUrl(url);

    // Показываем диалог, чтобы пользователь вставил код
    bool ok = false;
    QString code = QInputDialog::getText(
        nullptr,
        "Авторизация",
        "Скопируйте код из браузера:",
        QLineEdit::Normal,
        "",
        &ok
        );

    if (ok && !code.isEmpty())
        exchangeCodeForToken(code.trimmed());
    else
        emit authFailed("Отменено пользователем");
}

// ============================================================
// OAuth: шаг 2 — обменять код на токен
// ============================================================

void ShikimoriAuth::exchangeCodeForToken(const QString &code)
{
    QNetworkRequest request(QUrl("https://shikimori.io/oauth/token"));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");

    QUrlQuery params;
    params.addQueryItem("grant_type",    "authorization_code");
    params.addQueryItem("client_id",     m_clientId);
    params.addQueryItem("client_secret", m_clientSecret);
    params.addQueryItem("code",          code);
    params.addQueryItem("redirect_uri",  m_redirectUri);

    QNetworkReply *reply = m_manager->post(
        request,
        params.query(QUrl::FullyEncoded).toUtf8()
        );

    connect(reply, &QNetworkReply::finished,
            this, [this, reply]() {
                handleAuthCodeReply(reply);
            });
}

void ShikimoriAuth::handleAuthCodeReply(QNetworkReply *reply)
{
    const QNetworkReply::NetworkError netError = reply->error();
    const QString errorString  = reply->errorString();
    const QByteArray payload   = reply->readAll();

    reply->deleteLater();

    if (netError != QNetworkReply::NoError)
    {
        emit authFailed(errorString);
        return;
    }

    const QJsonObject obj = QJsonDocument::fromJson(payload).object();

    if (!applyTokenResponse(obj))
    {
        emit authFailed("Не удалось получить токен");
        return;
    }

    fetchUserInfo();
}

// ============================================================
// Токены: разбор ответа /oauth/token
// ============================================================

bool ShikimoriAuth::applyTokenResponse(const QJsonObject &obj)
{
    const QString accessToken = obj.value("access_token").toString();

    if (accessToken.isEmpty())
        return false;

    m_accessToken = accessToken;

    // При обновлении Shikimori присылает новую пару токенов —
    // refresh_token тоже меняется, его обязательно сохраняем
    const QString refreshToken = obj.value("refresh_token").toString();

    if (!refreshToken.isEmpty())
        m_refreshToken = refreshToken;

    // Срок жизни токена. Shikimori отдаёт expires_in в секундах
    // (обычно 86400) — по нему понимаем, когда пора обновляться
    const QJsonValue expiresValue = obj.value("expires_in");

    int expiresIn = 0;

    if (expiresValue.isDouble())
        expiresIn = expiresValue.toInt();
    else if (expiresValue.isString())
        expiresIn = expiresValue.toString().toInt();

    m_tokenExpiresAt = (expiresIn > 0)
                           ? QDateTime::currentDateTimeUtc().addSecs(expiresIn)
                           : QDateTime();

    saveTokens();

    return true;
}

bool ShikimoriAuth::needsRefresh() const
{
    if (m_accessToken.isEmpty())
        return false;

    // Срок неизвестен (токен сохранён старой версией приложения) —
    // узнаем о проблеме по ответу 401
    if (!m_tokenExpiresAt.isValid())
        return false;

    // Обновляем за 2 минуты до конца, чтобы не ловить 401 на середине
    return QDateTime::currentDateTimeUtc()
           >= m_tokenExpiresAt.addSecs(-120);
}

void ShikimoriAuth::clearSession()
{
    m_accessToken.clear();
    m_refreshToken.clear();
    m_tokenExpiresAt = QDateTime();

    saveTokens();
}

// ============================================================
// OAuth: обновление токена по refresh_token
// ============================================================

void ShikimoriAuth::refreshAccessToken(std::function<void(RefreshResult)> done)
{
    if (m_refreshToken.isEmpty() || m_clientId.isEmpty())
    {
        if (done)
            done(RefreshResult::Rejected);

        return;
    }

    QNetworkRequest request(QUrl("https://shikimori.io/oauth/token"));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      "application/x-www-form-urlencoded");

    QUrlQuery params;
    params.addQueryItem("grant_type",    "refresh_token");
    params.addQueryItem("client_id",     m_clientId);
    params.addQueryItem("client_secret", m_clientSecret);
    params.addQueryItem("refresh_token", m_refreshToken);

    QNetworkReply *reply = m_manager->post(
        request,
        params.query(QUrl::FullyEncoded).toUtf8()
        );

    connect(reply, &QNetworkReply::finished,
            this, [this, reply, done]() {
                const QNetworkReply::NetworkError netError = reply->error();
                const int statusCode = reply->attribute(
                                                   QNetworkRequest::HttpStatusCodeAttribute
                                                   ).toInt();
                const QByteArray payload = reply->readAll();

                reply->deleteLater();

                if (netError != QNetworkReply::NoError)
                {
                    // 400/401/403 — сервер не принял refresh_token,
                    // сессия действительно мертва. А вот отсутствие
                    // интернета сессию убивать не должно.
                    const bool rejected = (statusCode == 400
                                           || statusCode == 401
                                           || statusCode == 403);

                    if (rejected)
                        clearSession();

                    if (done)
                        done(rejected ? RefreshResult::Rejected
                                      : RefreshResult::Failed);

                    return;
                }

                const QJsonObject obj =
                    QJsonDocument::fromJson(payload).object();

                if (!applyTokenResponse(obj))
                {
                    clearSession();

                    if (done)
                        done(RefreshResult::Rejected);

                    return;
                }

                if (done)
                    done(RefreshResult::Ok);
            });
}

// ============================================================
// Whoami — получить ник и ID пользователя
// ============================================================

void ShikimoriAuth::fetchUserInfo()
{
    QNetworkRequest request(QUrl("https://shikimori.io/api/users/whoami"));
    request.setRawHeader("Authorization",
                         "Bearer " + m_accessToken.toUtf8());
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "anilection/1.0");

    QNetworkReply *reply = m_manager->get(request);

    connect(reply, &QNetworkReply::finished,
            this, [this, reply]() {
                handleWhoamiReply(reply);
            });
}

void ShikimoriAuth::handleWhoamiReply(QNetworkReply *reply)
{
    const QNetworkReply::NetworkError netError = reply->error();
    const int statusCode = reply->attribute(
                                       QNetworkRequest::HttpStatusCodeAttribute
                                       ).toInt();
    const QString errorString = reply->errorString();
    const QByteArray payload  = reply->readAll();

    reply->deleteLater();

    if (netError != QNetworkReply::NoError)
    {
        // Токен протух — пробуем молча обновить и повторить один раз
        if (statusCode == 401)
        {
            if (!m_whoamiRetriedAfterRefresh && !m_refreshToken.isEmpty())
            {
                m_whoamiRetriedAfterRefresh = true;

                refreshAccessToken([this](RefreshResult result) {
                    if (result == RefreshResult::Ok)
                    {
                        fetchUserInfo();
                    }
                    else if (result == RefreshResult::Rejected)
                    {
                        emit sessionExpired(
                            "Сессия Shikimori истекла. Войдите заново."
                            );
                    }

                    // Failed — нет связи; молчим, узнаем при синхронизации
                });

                return;
            }

            clearSession();
            emit sessionExpired("Сессия Shikimori истекла. Войдите заново.");
            return;
        }

        emit authFailed(errorString);
        return;
    }

    QJsonObject obj = QJsonDocument::fromJson(payload).object();

    QString nickname = obj.value("nickname").toString();

    if (!nickname.isEmpty())
        m_userName = nickname;

    // Аватар: в ответе есть готовые размеры, берём самый крупный,
    // иначе на экране он выглядит размытым
    const QJsonObject images = obj.value("image").toObject();

    QString avatar = images.value("x160").toString();

    if (avatar.isEmpty())
        avatar = images.value("x148").toString();

    if (avatar.isEmpty())
        avatar = images.value("x80").toString();

    // Запасной вариант — общее поле avatar (обычно маленькое, 48px)
    if (avatar.isEmpty())
        avatar = obj.value("avatar").toString();

    if (!avatar.isEmpty())
        m_avatarUrl = avatar;

    // id может прийти и числом, и строкой — обрабатываем оба случая
    QJsonValue idVal = obj.value("id");
    if (idVal.isDouble())
        m_userId = QString::number(idVal.toInt());
    else
        m_userId = idVal.toString();

    saveTokens();

    emit authenticated(nickname);
}

// ============================================================
// Токены — сохранение / загрузка
// ============================================================

void ShikimoriAuth::saveTokens() const
{
    QSettings settings;
    settings.setValue("shikimori/access_token",  m_accessToken);
    settings.setValue("shikimori/refresh_token", m_refreshToken);
    settings.setValue("shikimori/user_id",       m_userId);
    settings.setValue("shikimori/user_name",     m_userName);
    settings.setValue("shikimori/avatar_url",    m_avatarUrl);

    // 0 — срок неизвестен (например, токен получен старой версией)
    settings.setValue(
        "shikimori/expires_at",
        m_tokenExpiresAt.isValid() ? m_tokenExpiresAt.toSecsSinceEpoch() : 0
        );
}

void ShikimoriAuth::loadTokens()
{
    // Имя и аватар тоже помним между запусками
    QSettings stored;
    m_userName  = stored.value("shikimori/user_name").toString();
    m_avatarUrl = stored.value("shikimori/avatar_url").toString();

    QSettings settings;
    m_accessToken  = settings.value("shikimori/access_token").toString();
    m_refreshToken = settings.value("shikimori/refresh_token").toString();
    m_userId       = settings.value("shikimori/user_id").toString();

    const qint64 expiresAt =
        settings.value("shikimori/expires_at", 0).toLongLong();

    m_tokenExpiresAt = (expiresAt > 0)
                           ? QDateTime::fromSecsSinceEpoch(expiresAt).toUTC()
                           : QDateTime();

    // Если токен есть, а ID почему-то пустой — запрашиваем whoami
    if (!m_accessToken.isEmpty() && m_userId.isEmpty())
        fetchUserInfo();
}

// ============================================================
// Загрузка списка аниме пользователя
// ============================================================

void ShikimoriAuth::fetchStatsRates()
{
    m_statsMode = true;
    fetchUserAnimeList();
}

void ShikimoriAuth::fetchUserAnimeList()
{
    if (!isAuthenticated())
    {
        emit animeListFailed("Не авторизован");
        return;
    }

    if (m_userId.isEmpty())
    {
        emit animeListFailed(
            "Не удалось определить ID пользователя. "
            "Попробуйте войти заново."
            );
        return;
    }

    m_ratesRetriedAfterRefresh = false;

    // Токен, у которого истёк срок, обновляем ДО запроса — тогда
    // обычная синхронизация не спотыкается о просроченную сессию
    if (needsRefresh() && !m_refreshToken.isEmpty())
    {
        refreshAccessToken([this](RefreshResult result) {
            switch (result)
            {
            case RefreshResult::Ok:
                m_collectedRates = QJsonArray();
                fetchRatesPage(1);
                break;

            case RefreshResult::Rejected:
                emit sessionExpired(
                    "Сессия Shikimori истекла. Войдите заново."
                    );
                break;

            case RefreshResult::Failed:
                emit animeListFailed(
                    "Не удалось обновить токен: нет связи с Shikimori."
                    );
                break;
            }
        });

        return;
    }

    m_collectedRates = QJsonArray();
    fetchRatesPage(1);
}

void ShikimoriAuth::fetchRatesPage(int page)
{
    QString query =
        "query($userId: ID, $page: Int) {"
        "  userRates(userId: $userId, targetType: Anime, "
        "            limit: 50, page: $page) {"
        "    score"
        "    status"
        "    episodes"
        "    createdAt"
        "    updatedAt"
        "    anime {"
        "      id"
        "      name"
        "      russian"
        "      episodes"
        "      score"
        "      poster {"
        "        originalUrl"
        "        mainUrl"
        "      }"
        "    }"
        "  }"
        "}";

    QJsonObject variables;
    variables["userId"] = m_userId;
    variables["page"]   = page;

    QJsonObject jsonBody;
    jsonBody["query"]     = query;
    jsonBody["variables"] = variables;

    QJsonDocument doc(jsonBody);
    QByteArray requestBody = doc.toJson();

    QNetworkRequest request(QUrl("https://shikimori.io/api/graphql"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Authorization",
                         "Bearer " + m_accessToken.toUtf8());
    request.setRawHeader("User-Agent", "anilection/1.0");

    QNetworkReply *reply = m_manager->post(request, requestBody);

    connect(reply, &QNetworkReply::finished,
            this, [this, reply, page]() {
                handleRatesReply(reply, page);
            });
}

void ShikimoriAuth::handleRatesReply(QNetworkReply *reply, int page)
{
    const QNetworkReply::NetworkError netError = reply->error();
    const int statusCode = reply->attribute(
                                       QNetworkRequest::HttpStatusCodeAttribute
                                       ).toInt();
    const QString errorString = reply->errorString();
    const QByteArray data     = reply->readAll();

    reply->deleteLater();

    // ---------- Ошибки сети ----------
    if (netError != QNetworkReply::NoError)
    {
        // 429 — слишком часто. Ждём и повторяем ту же страницу.
        if (statusCode == 429)
        {
            m_nextPage = page;
            m_paginationTimer->start(5000);
            return;
        }

        // 401 — токен протух. Один раз пробуем обновить его молча.
        if (statusCode == 401)
        {
            if (!m_ratesRetriedAfterRefresh && !m_refreshToken.isEmpty())
            {
                m_ratesRetriedAfterRefresh = true;

                refreshAccessToken([this](RefreshResult result) {
                    switch (result)
                    {
                    case RefreshResult::Ok:
                        m_collectedRates = QJsonArray();
                        fetchRatesPage(1);
                        break;

                    case RefreshResult::Rejected:
                        emit sessionExpired(
                            "Сессия Shikimori истекла. Войдите заново."
                            );
                        break;

                    case RefreshResult::Failed:
                        emit animeListFailed(
                            "Не удалось обновить токен: нет связи с Shikimori."
                            );
                        break;
                    }
                });

                return;
            }

            clearSession();
            emit sessionExpired("Сессия Shikimori истекла. Войдите заново.");
            return;
        }

        if (m_statsMode)
        {
            m_statsMode = false;
            emit statsRatesFailed(errorString);
        }
        else
        {
            emit animeListFailed(errorString);
        }

        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(data);
    QJsonObject root = doc.object();

    // ---------- Ошибки GraphQL ----------
    if (root.contains("errors"))
    {
        QJsonArray errs = root.value("errors").toArray();

        if (!errs.isEmpty())
        {
            QString msg = errs.first().toObject()
            .value("message").toString();
            emit animeListFailed(msg);
            return;
        }
    }

    QJsonObject dataObj = root.value("data").toObject();
    QJsonArray batch = dataObj.value("userRates").toArray();

    // Копим
    for (const QJsonValue &v : std::as_const(batch))
        m_collectedRates.append(v);

    // Если страница полная — просим следующую с паузой
    if (batch.size() >= 50)
    {
        m_nextPage = page + 1;
        m_paginationTimer->start(1500);   // 1.5 сек между страницами
        return;
    }

    // Готово
    if (m_statsMode)
    {
        m_statsMode = false;
        emit statsRatesReceived(m_collectedRates);
    }
    else
    {
        emit animeListReceived(m_collectedRates);
    }
}