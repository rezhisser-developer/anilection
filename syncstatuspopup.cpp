#include "syncstatuspopup.h"

#include "theme.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

SyncStatusPopup::SyncStatusPopup(QWidget *parent)
    : QWidget(parent, Qt::Popup)
{
    setObjectName("SyncStatusPopup");
    setAttribute(Qt::WA_DeleteOnClose, false);
    setStyleSheet(
        QString("#SyncStatusPopup {"
                "    background-color: %1;"
                "    border: 1px solid %2;"
                "    border-radius: %3px;"
                "}")
            .arg(Theme::Color::DialogBg(),
                 Theme::Color::Border(),
                 QString::number(Theme::Size::RadiusMedium)));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto *title = new QLabel("Что синхронизировать", this);
    title->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontM)));

    layout->addWidget(title);

    struct Entry
    {
        const char *key;
        const char *label;
    };

    const Entry entries[] = {
        { "watching",  "Смотрю" },
        { "completed", "Просмотрено" },
        { "planned",   "Планирую" },
        { "on_hold",   "Отложено" },
        { "dropped",   "Брошено" },
    };

    for (const Entry &entry : entries)
    {
        auto *box = new QCheckBox(QString::fromUtf8(entry.label), this);
        box->setCursor(Qt::PointingHandCursor);
        box->setChecked(true);
        box->setStyleSheet(
            QString("QCheckBox { color: %1; font-size: %2px; spacing: 8px; }"
                    "QCheckBox::indicator {"
                    "    width: 16px; height: 16px;"
                    "    border: 1px solid %3;"
                    "    border-radius: 4px;"
                    "    background-color: %4;"
                    "}"
                    "QCheckBox::indicator:checked {"
                    "    background-color: %5;"
                    "    border: 1px solid %5;"
                    "}")
                .arg(Theme::Color::TextPrimary(),
                     QString::number(Theme::Size::FontM),
                     Theme::Color::Border(),
                     Theme::Color::InputBg(),
                     Theme::Color::AccentBlue()));

        connect(box, &QCheckBox::toggled, this, [this](bool) {
            QSet<QString> selected;

            for (const Item &item : std::as_const(m_items))
            {
                if (item.box && item.box->isChecked())
                    selected.insert(item.key);
            }

            emit statusesChanged(selected);
        });

        m_items.append({ QString::fromLatin1(entry.key), box });
        layout->addWidget(box);
    }

    layout->addSpacing(2);

    auto *row = new QHBoxLayout();
    row->setSpacing(8);

    auto *allButton = new QPushButton("Все", this);
    auto *noneButton = new QPushButton("Ничего", this);

    for (QPushButton *button : { allButton, noneButton })
    {
        // Высота с запасом: у темы padding 8px сверху/снизу, при меньшей
        // высоте текст обрезался снизу
        button->setFixedHeight(34);
        button->setMinimumWidth(74);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setStyleSheet(
            QString("QPushButton {"
                    "    color: white;"
                    "    background-color: %1;"
                    "    border: 1px solid %2;"
                    "    border-radius: %3px;"
                    "    font-size: %4px;"
                    "    padding: 4px 12px;"
                    "}"
                    "QPushButton:hover {"
                    "    background-color: %2;"
                    "}")
                .arg(Theme::Color::AccentBlue(),
                     Theme::Color::AccentBlueHover(),
                     QString::number(Theme::Size::RadiusMedium),
                     QString::number(Theme::Size::FontS)));
    }

    connect(allButton, &QPushButton::clicked, this, [this]() { applyAll(true); });
    connect(noneButton, &QPushButton::clicked, this, [this]() { applyAll(false); });

    row->addWidget(allButton);
    row->addWidget(noneButton);

    layout->addLayout(row);
}

void SyncStatusPopup::setStatuses(const QSet<QString> &statuses)
{
    const QSignalBlocker blocker(this);

    for (const Item &item : std::as_const(m_items))
    {
        if (item.box)
            item.box->setChecked(statuses.contains(item.key));
    }
}

void SyncStatusPopup::applyAll(bool on)
{
    for (const Item &item : std::as_const(m_items))
    {
        if (item.box)
            item.box->setChecked(on);
    }
}
