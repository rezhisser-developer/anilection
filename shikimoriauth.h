#ifndef SHIKIMORIAUTH_H
#define SHIKIMORIAUTH_H

#include <QObject>
#include <QString>
#include <QJsonArray>
#include <QJsonObject>
#include <QDateTime>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

class ShikimoriAuth : public QObject
{
    Q_OBJECT

public:
    explicit ShikimoriAuth(QObject *parent = nullptr);

    // Данные приложения Shikimori. Нужны не только для входа,
    // но и для обновления токена (refresh), поэтому их задают
    // сразу при старте, а не только в момент авторизации.
    void setClientCredentials(const QString &clientId,
                              const QString &clientSecret);

    // ---------- OAuth ----------
    void startAuthFlow(const QString &clientId,
                       const QString &clientSecret);

    bool isAuthenticated() const { return !m_accessToken.isEmpty(); }
    QString accessToken() const { return m_accessToken; }

    // Имя вошедшего пользователя (для статистики и подписи)
    QString userName() const { return m_userName; }
    QString userId()   const { return m_userId; }
    QString avatarUrl() const { return m_avatarUrl; }

    // Запросить ник и аватар заново (whoami)
    void refreshUserInfo() { fetchUserInfo(); }

    void loadTokens();
    void saveTokens() const;

    // ---------- API ----------
    void fetchUserAnimeList();

    // То же самое, но результат пойдёт отдельным сигналом:
    // нужно для статистики, чтобы не запускать синхронизацию
    void fetchStatsRates();

signals:
    void authenticated(const QString &username);
    void authFailed(const QString &error);

    // Сессия больше не действительна (обновить токен не удалось):
    // токены стёрты, нужно войти заново
    void sessionExpired(const QString &message);

    void animeListReceived(const QJsonArray &rates);
    void animeListFailed(const QString &error);
    void statsRatesReceived(const QJsonArray &rates);
    void statsRatesFailed(const QString &error);

private slots:
    void handleAuthCodeReply(QNetworkReply *reply);
    void handleWhoamiReply(QNetworkReply *reply);

private:
    // Результат попытки обновить токен
    enum class RefreshResult
    {
        Ok,         // токен обновлён
        Rejected,   // сервер не принял refresh_token — сессия мертва
        Failed      // нет связи/сервер недоступен — сессию не трогаем
    };

    // ---------- OAuth: внутренние шаги ----------
    void exchangeCodeForToken(const QString &code);
    void fetchUserInfo();

    // Разбирает ответ /oauth/token и обновляет токены.
    // false — если access_token не пришёл.
    bool applyTokenResponse(const QJsonObject &obj);

    // Пора ли обновлять токен заранее (срок истёк или истекает)
    bool needsRefresh() const;

    // Обновление по refresh_token. done(Ok) — можно повторять запрос.
    void refreshAccessToken(std::function<void(RefreshResult)> done);

    // Полный сброс сессии (токены стираются из QSettings)
    void clearSession();

    // ---------- Пагинация rates ----------
    void fetchRatesPage(int page);
    void handleRatesReply(QNetworkReply *reply, int page);

    // ---------- Данные авторизации ----------
    QString   m_accessToken;
    QString   m_refreshToken;
    QString   m_userId;
    QString   m_userName;
    QString   m_avatarUrl;
    QDateTime m_tokenExpiresAt;      // UTC; невалидный — срок неизвестен

    QString m_clientId;
    QString m_clientSecret;
    QString m_redirectUri = "urn:ietf:wg:oauth:2.0:oob";

    // ---------- Состояние синхронизации ----------
    QJsonArray m_collectedRates;
    bool m_statsMode = false;   // запрос сделан ради статистики
    int        m_nextPage = 1;

    // Повторяли ли запрос после обновления токена (чтобы не зациклиться)
    bool m_ratesRetriedAfterRefresh  = false;
    bool m_whoamiRetriedAfterRefresh = false;

    // ---------- Сеть ----------
    QNetworkAccessManager *m_manager         = nullptr;
    QTimer                *m_paginationTimer = nullptr;
};

#endif // SHIKIMORIAUTH_H
