#include "filterstate.h"

bool FilterState::isEmpty() const
{
    for (auto it = m_facets.cbegin(); it != m_facets.cend(); ++it)
    {
        for (auto value = it.value().cbegin(); value != it.value().cend();
             ++value)
        {
            if (value.value() != Mode::Off)
                return false;
        }
    }

    return true;
}

int FilterState::activeCount() const
{
    int count = 0;

    for (auto it = m_facets.cbegin(); it != m_facets.cend(); ++it)
    {
        for (auto value = it.value().cbegin(); value != it.value().cend();
             ++value)
        {
            if (value.value() != Mode::Off)
                ++count;
        }
    }

    return count;
}

FilterState::Mode FilterState::mode(const QString &facet,
                                    const QString &value) const
{
    return m_facets.value(facet).value(value, Mode::Off);
}

void FilterState::setMode(const QString &facet, const QString &value,
                          Mode mode)
{
    if (value.isEmpty())
        return;

    if (mode == Mode::Off)
    {
        auto facetIt = m_facets.find(facet);

        if (facetIt == m_facets.end())
            return;

        facetIt->remove(value);

        if (facetIt->isEmpty())
            m_facets.erase(facetIt);

        return;
    }

    m_facets[facet][value] = mode;
}

void FilterState::cycle(const QString &facet, const QString &value)
{
    switch (mode(facet, value))
    {
    case Mode::Off:
        setMode(facet, value, Mode::Include);
        break;
    case Mode::Include:
        setMode(facet, value, Mode::Exclude);
        break;
    case Mode::Exclude:
        setMode(facet, value, Mode::Off);
        break;
    }
}

void FilterState::clear()
{
    m_facets.clear();
}

void FilterState::clearFacet(const QString &facet)
{
    m_facets.remove(facet);
}

QStringList FilterState::included(const QString &facet) const
{
    QStringList result;

    const QHash<QString, Mode> map = m_facets.value(facet);

    for (auto it = map.cbegin(); it != map.cend(); ++it)
    {
        if (it.value() == Mode::Include)
            result.append(it.key());
    }

    return result;
}

QStringList FilterState::excluded(const QString &facet) const
{
    QStringList result;

    const QHash<QString, Mode> map = m_facets.value(facet);

    for (auto it = map.cbegin(); it != map.cend(); ++it)
    {
        if (it.value() == Mode::Exclude)
            result.append(it.key());
    }

    return result;
}

QStringList FilterState::activeFacets() const
{
    QStringList result;

    for (auto it = m_facets.cbegin(); it != m_facets.cend(); ++it)
    {
        for (auto value = it.value().cbegin(); value != it.value().cend();
             ++value)
        {
            if (value.value() != Mode::Off)
            {
                result.append(it.key());
                break;
            }
        }
    }

    return result;
}

bool FilterState::matches(const QHash<QString, QStringList> &values) const
{
    for (auto it = m_facets.cbegin(); it != m_facets.cend(); ++it)
    {
        const QString facet = it.key();

        QStringList include;
        QStringList exclude;

        for (auto value = it.value().cbegin(); value != it.value().cend();
             ++value)
        {
            if (value.value() == Mode::Include)
                include.append(value.key());
            else if (value.value() == Mode::Exclude)
                exclude.append(value.key());
        }

        if (include.isEmpty() && exclude.isEmpty())
            continue;

        const QStringList cardValues = values.value(facet);

        // Хотя бы одно из включённых значений должно быть у карточки
        if (!include.isEmpty())
        {
            bool found = false;

            for (const QString &cardValue : cardValues)
            {
                if (include.contains(cardValue))
                {
                    found = true;
                    break;
                }
            }

            if (!found)
                return false;
        }

        // Ни одного исключённого значения быть не должно
        for (const QString &cardValue : cardValues)
        {
            if (exclude.contains(cardValue))
                return false;
        }
    }

    return true;
}
