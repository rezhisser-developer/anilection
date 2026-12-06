#ifndef SHIKIMORIRATES_H
#define SHIKIMORIRATES_H

#include <QHash>
#include <QJsonArray>
#include <QString>

// ============================================================
// Разбор ответа Shikimori (userRates)
// ============================================================
//
// Вынесено из MainWindow, чтобы разбор JSON был в одном месте:
// им пользуются и полная синхронизация, и синхронизация одного списка.

struct ShikimoriRate
{
    int     animeId        = 0;
    QString name;
    QString russianName;
    int     episodes       = 0;   // всего серий
    int     watchedEpisodes = 0;  // просмотрено пользователем
    double  shikimoriScore = 0.0;
    double  personalScore  = 0.0;
    QString status;               // watching / completed / planned / ...
    QString createdAt;            // когда добавлено
    QString updatedAt;            // когда менялось (дата просмотра)
    QString posterUrl;
};

namespace ShikimoriRates
{

// animeId → запись. Записи без id пропускаются.
QHash<int, ShikimoriRate> parse(const QJsonArray &rates);

// Статус Shikimori → название списка приложения
// («Смотрю», «Просмотрено», «Планирую», «Отложено», «Брошено»).
// Пустая строка — статус неизвестен.
QString listNameForStatus(const QString &status);

} // namespace ShikimoriRates

#endif // SHIKIMORIRATES_H
