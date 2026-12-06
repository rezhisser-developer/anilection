#ifndef FILTERSTATE_H
#define FILTERSTATE_H

#include <QHash>
#include <QString>
#include <QStringList>

// ============================================================
// Состояние фильтра
// ============================================================
//
// Фильтр состоит из фасет: «жанр», «студия», «тип» и так далее.
// Каждое значение внутри фасеты может быть:
//   Off     — не участвует в фильтре,
//   Include — карточка должна иметь это значение,
//   Exclude — карточка не должна иметь это значение.
//
// Правила: все фасеты с включёнными значениями должны совпасть,
// а исключённых значений у карточки быть не должно.

class FilterState
{
public:
    enum class Mode
    {
        Off,
        Include,
        Exclude
    };

    bool isEmpty() const;
    int  activeCount() const;

    Mode mode(const QString &facet, const QString &value) const;
    void setMode(const QString &facet, const QString &value, Mode mode);

    // Off → Include → Exclude → Off
    void cycle(const QString &facet, const QString &value);

    void clear();
    void clearFacet(const QString &facet);

    QStringList included(const QString &facet) const;
    QStringList excluded(const QString &facet) const;

    // Ключи фасет, у которых есть хоть одно активное значение
    QStringList activeFacets() const;

    // values — значения карточки для каждой фасеты
    bool matches(const QHash<QString, QStringList> &values) const;

    QHash<QString, QHash<QString, Mode>> facets() const { return m_facets; }

private:
    QHash<QString, QHash<QString, Mode>> m_facets;
};

#endif // FILTERSTATE_H
