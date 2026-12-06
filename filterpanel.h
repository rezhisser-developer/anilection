#ifndef FILTERPANEL_H
#define FILTERPANEL_H

#include <QElapsedTimer>
#include <QFrame>
#include <QList>
#include <QString>
#include <QStringList>

#include "filterstate.h"

class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

// Одна группа фильтров: «Жанры», «Студии», «Тип»…
struct FilterFacet
{
    QString     key;      // genre / theme / studio / kind / status / year
    QString     title;    // «ЖАНРЫ»
    QStringList values;   // доступные значения
};

// ============================================================
// Всплывающая панель фильтров
// ============================================================
//
// Открывается справа от кнопки «Фильтр». Каждое значение — плашка:
// один клик включает, второй — исключает, третий — сбрасывает.

class FilterPanel : public QFrame
{
    Q_OBJECT

public:
    explicit FilterPanel(QWidget *parent = nullptr);

    void setFacets(const QList<FilterFacet> &facets);
    void setState(const FilterState &state);
    void setHintText(const QString &text);

    FilterState state() const { return m_state; }

    // Панель только что закрыли кликом мимо неё (нужно, чтобы кнопка
    // «Фильтр» не открывала её заново тем же кликом)
    bool wasJustHidden(int ms) const;

signals:
    // Просим закрыть панель (плавно закроет главное окно)
    void closeRequested();
    void changed();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Chip
    {
        QString      facet;
        QString      value;
        QPushButton *button = nullptr;
    };

    FilterState        m_state;
    QList<FilterFacet> m_facets;

    QWidget     *m_content       = nullptr;
    QVBoxLayout *m_contentLayout = nullptr;
    QScrollArea *m_scroll        = nullptr;
    QLabel      *m_hint          = nullptr;

    QList<Chip> m_chips;
    QElapsedTimer m_hideTimer;

    void rebuild();
    void refreshChipStyles();
    QString chipStyle(FilterState::Mode mode) const;
    static QString chipText(const QString &value, FilterState::Mode mode);
};

#endif // FILTERPANEL_H
