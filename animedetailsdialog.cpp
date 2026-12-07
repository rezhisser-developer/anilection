#include "animedetailsdialog.h"

#include "animecardwidget.h"
#include "collectionstore.h"
#include "postereditor.h"

#include <QDir>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QScreen>
#include <QBuffer>
#include "flowlayout.h"
#include "scorespinbox.h"
#include "shikimoriinfo.h"
#include "theme.h"

#include <QDesktopServices>
#include <QEvent>
#include <QFile>
#include <QPalette>
#include <QColor>
#include <QHeaderView>
#include <QTextCharFormat>
#include <QCalendarWidget>
#include <QDateEdit>
#include <QDate>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QUrl>
#include <QVBoxLayout>

namespace
{

// Небольшая «плашка» — жанр, тема, оценка
QLabel *makeChip(const QString &text, const QString &color, QWidget *parent)
{
    auto *chip = new QLabel(text, parent);
    chip->setStyleSheet(
        QString(
            "QLabel {"
            "    color: %1;"
            "    background-color: %2;"
            "    border-radius: 9px;"
            "    padding: 4px 10px;"
            "    font-size: 13px;"
            "}"
            )
            .arg(color, Theme::Color::AccentBg())
        );

    return chip;
}

// Мелкий заголовок раздела
QLabel *makeCaption(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(
        QString(
            "color: %1;"
            "    font-size: %2px;"
            "    font-weight: bold;"
            "    letter-spacing: 1px;"
            )
            .arg(Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontXS))
        );

    return label;
}

// Строка из плашек с переносом
QWidget *makeChips(const QStringList &items, QWidget *parent)
{
    auto *container = new QWidget(parent);

    auto *layout = new FlowLayout(container, 0, 6, 6);

    for (const QString &item : items)
        layout->addWidget(makeChip(item, Theme::Color::TextPrimary(),
                                   container));

    return container;
}

QLabel *makeText(const QString &text, QWidget *parent,
                 const QString &color, int fontSize)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setMaximumWidth(420);
    label->setStyleSheet(QString("color: %1; font-size: %2px;")
                             .arg(color, QString::number(fontSize)));

    return label;
}

QString formatScore(double score)
{
    if (score <= 0)
        return QString();

    return QString::number(score, 'f', 1);
}

// Редакторы в режиме правки: акцентный контур показывает,
// что значение можно менять
QString spinBoxStyle(int fontSize, bool bold = false)
{
    return QString(
        "QSpinBox, QDoubleSpinBox {"
        "    background-color: %1;"
        "    color: %2;"
        "    border: 1px solid %3;"
        "    border-radius: 7px;"
        "    padding: 2px 6px;"
        "    font-size: %4px;"
        "    font-weight: %5;"
        "    selection-background-color: %6;"
        "}"
        "QSpinBox:focus, QDoubleSpinBox:focus {"
        "    border: 1px solid %7;"
        "}"
        )
        .arg(Theme::Color::InputBg(),
             Theme::Color::TextPrimary(),
             Theme::Color::AccentBlueBorder(),
             QString::number(fontSize),
             bold ? QStringLiteral("bold") : QStringLiteral("normal"),
             Theme::Color::AccentHover(),
             Theme::Color::AccentBlue());
}

// Оценка: принимаем и точку, и запятую как разделитель
// (реализация — в scorespinbox.h)

// Второстепенная кнопка (Отмена)
QString secondaryButtonStyle()
{
    return QString(
        "QPushButton {"
        "    color: %1;"
        "    background: transparent;"
        "    border: 1px solid %2;"
        "    border-radius: 8px;"
        "    padding: 0 16px;"
        "    font-size: 14px;"
        "}"
        "QPushButton:hover {"
        "    background-color: %3;"
        "    color: %4;"
        "}"
        )
        .arg(Theme::Color::TextSecondary(),
             Theme::Color::Border(),
             Theme::Color::SurfaceHover(),
             Theme::Color::TextPrimary());
}

} // namespace

// ============================================================
// Конструктор
// ============================================================

AnimeDetailsDialog::AnimeDetailsDialog(AnimeCardWidget *card,
                                       QNetworkAccessManager *network,
                                       QWidget *parent,
                                       bool editMode)
    : QDialog(parent),
    m_card(card),
    m_network(network)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(true);
    setWindowTitle("Аниме");

    // Окно ровно по главному окну: затемнение по краям — это его фон
    if (parent)
    {
        setGeometry(QRect(parent->mapToGlobal(QPoint(0, 0)),
                          parent->size()));
    }

    buildUi();

    setFocusProxy(m_panel);
    setFocus();

    setEditMode(editMode);

    fetchInfo();
}

// ============================================================
// Интерфейс
// ============================================================

void AnimeDetailsDialog::buildUi()
{
    if (!m_card)
        return;

    QVBoxLayout *outer = new QVBoxLayout(this);
    outer->setContentsMargins(20, 14, 20, 20);
    outer->setSpacing(8);

    // ---------- Крестик ----------
    QHBoxLayout *topRow = new QHBoxLayout();
    topRow->addStretch();

    QPushButton *closeButton = new QPushButton("✕", this);
    closeButton->setFixedSize(34, 34);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setToolTip("Закрыть (Esc)");
    closeButton->setStyleSheet(
        QString(
            "QPushButton {"
            "    color: %1;"
            "    background: transparent;"
            "    border: none;"
            "    border-radius: 17px;"
            "    font-size: 17px;"
            "}"
            "QPushButton:hover {"
            "    color: %2;"
            "    background-color: %3;"
            "}"
            )
            .arg(Theme::Color::TextSecondary(),
                 Theme::Color::TextPrimary(),
                 Theme::Color::SurfaceHover())
        );

    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);

    topRow->addWidget(closeButton);
    outer->addLayout(topRow);

    outer->addStretch(1);

    // ---------- Панель по центру ----------
    QHBoxLayout *centerRow = new QHBoxLayout();
    centerRow->addStretch(1);

    m_panel = new QWidget(this);
    m_panel->setObjectName("DetailsPanel");
    m_panel->setAttribute(Qt::WA_StyledBackground, true);
    m_panel->setStyleSheet(
        QString(
            "#DetailsPanel {"
            "    background-color: %1;"
            "    border: 1px solid %2;"
            "    border-radius: 16px;"
            "}"
            )
            .arg(Theme::Color::Surface(), Theme::Color::Border())
        );

    QHBoxLayout *panelLayout = new QHBoxLayout(m_panel);
    panelLayout->setContentsMargins(24, 24, 24, 24);
    panelLayout->setSpacing(26);
    panelLayout->setAlignment(Qt::AlignVCenter);

    // Доступная высота: постер не должен вылезать за окно
    const int maxPosterHeight =
        qMax(260, qMin(560, (parentWidget() ? parentWidget()->height()
                                           : height()) - 140));

    // ---------- Постер (редактируемый) ----------
    m_posterEditor = new PosterEditor(m_network, m_panel);
    m_posterEditor->setCard(m_card);
    // Постер большой, но не больше экрана и строго в пропорции постера:
    // если слот «квадратнее» картинки, режим «заполнить» обрезает верх/низ
    const qreal posterRatio =
        static_cast<qreal>(PosterEditor::SlotWidth) / PosterEditor::SlotHeight;

    int posterHeight = PosterEditor::SlotHeight;
    int posterWidth = qRound(posterHeight * posterRatio);

    if (QScreen *screen = QGuiApplication::primaryScreen())
    {
        const QRect available = screen->availableGeometry();

        const int maxWidth  = qMax(280, available.width() / 2 - 120);
        const int maxHeight = qMax(300, qMin(maxPosterHeight,
                                             available.height() - 220));

        // Ограничиваем высоту, затем подгоняем ширину под ту же пропорцию
        posterHeight = qMin(posterHeight, maxHeight);
        posterWidth  = qRound(posterHeight * posterRatio);

        if (posterWidth > maxWidth)
        {
            posterWidth = maxWidth;
            posterHeight = qRound(posterWidth / posterRatio);
        }
    }

    m_posterEditor->setFixedSize(posterWidth, posterHeight);

    QVBoxLayout *posterColumn = new QVBoxLayout();
    posterColumn->setContentsMargins(0, 0, 0, 0);
    posterColumn->setSpacing(8);
    posterColumn->addWidget(m_posterEditor, 0, Qt::AlignTop | Qt::AlignHCenter);

    m_posterHint = new QLabel(
        QStringLiteral("Рекомендуемый размер: %1 × %2 (вертикальный).\n"
                       "Клик — выбрать файл, перетаскивание — двигать кадр,\n"
                       "правая кнопка — центрировать / вписать.")
            .arg(PosterEditor::SlotWidth).arg(PosterEditor::SlotHeight),
        m_panel);
    m_posterHint->setWordWrap(true);
    m_posterHint->setStyleSheet(
        QString("color: %1; font-size: %2px;")
            .arg(Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontS)));
    m_posterHint->setMaximumWidth(PosterEditor::SlotWidth);
    m_posterHint->hide();

    posterColumn->addWidget(m_posterHint);

    panelLayout->addLayout(posterColumn);

    // ---------- Правая колонка: прокрутка + кнопки ----------
    auto *rightColumn = new QVBoxLayout();
    rightColumn->setSpacing(12);

    auto *scroll = new QScrollArea(m_panel);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setMaximumHeight(maxPosterHeight);
    scroll->setMinimumWidth(470);
    scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        );

    auto *infoWidget = new QWidget();
    infoWidget->setStyleSheet("background: transparent;");

    auto *info = new QVBoxLayout(infoWidget);
    info->setContentsMargins(0, 0, 8, 0);
    info->setSpacing(12);

    const QString russian  = m_card->russianName().trimmed();
    const QString original = m_card->originalName().trimmed();

    const QString mainTitle = russian.isEmpty() ? original : russian;

    const bool hasOriginal = !russian.isEmpty()
                             && !original.isEmpty()
                             && russian != original;

    // ---------- Название: клик раскрывает оригинальное ----------
    m_titleLabel = makeText(mainTitle, infoWidget,
                            Theme::Color::TextPrimary(), Theme::Size::FontXL);
    m_titleLabel->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontXL)));

    m_titleBase = mainTitle;

    if (hasOriginal)
    {
        m_titleLabel->setTextFormat(Qt::RichText);
        m_titleLabel->setCursor(Qt::PointingHandCursor);
        m_titleLabel->setToolTip("Показать оригинальное название");
        m_titleLabel->installEventFilter(this);
    }

    info->addWidget(m_titleLabel);

    if (hasOriginal)
    {
        m_originalLabel = makeText(original, infoWidget,
                                   Theme::Color::TextSecondary(),
                                   Theme::Size::FontM);
        m_originalLabel->hide();
        info->addWidget(m_originalLabel);

        updateTitleText();
    }

    // ---------- Оценки ----------
    QHBoxLayout *scores = new QHBoxLayout();
    scores->setSpacing(8);

    const QString shikimoriScore = formatScore(m_card->shikimoriScore());

    scores->addWidget(makeChip(
        shikimoriScore.isEmpty()
            ? QStringLiteral("Shikimori: нет оценки")
            : QStringLiteral("Shikimori ★ %1").arg(shikimoriScore),
        Theme::Color::Gold(), infoWidget));

    // Личная оценка: плашка в обычном режиме, редактор — в режиме правки
    m_personalChip = makeChip(QStringLiteral("Моя ★ —"),
                              Theme::Color::TextPrimary(), infoWidget);
    scores->addWidget(m_personalChip);

    m_scoreSpin = new ScoreSpinBox(infoWidget);
    m_scoreSpin->setRange(0.0, 10.0);
    m_scoreSpin->setSingleStep(0.5);
    m_scoreSpin->setDecimals(1);
    m_scoreSpin->setSpecialValueText(QStringLiteral("—"));
    m_scoreSpin->setFixedSize(76, 28);
    m_scoreSpin->setStyleSheet(spinBoxStyle(Theme::Size::FontM));
    m_scoreSpin->setToolTip("Личная оценка: «—» значит «не оценено»");
    m_scoreSpin->hide();
    scores->addWidget(m_scoreSpin);

    scores->addStretch();
    info->addLayout(scores);

    // ---------- Тип и дата выхода (появятся после загрузки) ----------
    m_factsLabel = makeText(QString(), infoWidget,
                            Theme::Color::TextPrimary(), Theme::Size::FontL);
    m_factsLabel->setStyleSheet(
        QString("color: %1; font-size: %2px;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontL)));
    m_factsLabel->hide();
    info->addWidget(m_factsLabel);

    // ---------- Эпизоды ----------
    // ---------- Просмотрено: подпись или редактор ----------
    const int episodes = m_card->episodes();

    // Строка «Просмотрено — полоска прогресса — число»:
    // подпись слева, полоска посередине, справа только числа «13/13»
    QHBoxLayout *watchedRow = new QHBoxLayout();
    watchedRow->setSpacing(10);

    m_watchedLabel = makeText(QStringLiteral("Просмотрено"), infoWidget,
                              Theme::Color::TextPrimary(),
                              Theme::Size::FontM);
    m_watchedLabel->setWordWrap(false);
    watchedRow->addWidget(m_watchedLabel, 0);

    m_watchedSpin = new QSpinBox(infoWidget);
    m_watchedSpin->setRange(0, episodes > 0 ? episodes : 9999);
    m_watchedSpin->setFixedSize(76, 28);
    m_watchedSpin->setStyleSheet(spinBoxStyle(Theme::Size::FontM));
    m_watchedSpin->setToolTip("Сколько серий просмотрено");
    m_watchedSpin->hide();

    // Полоска прогресса обновляется сразу, пока крутишь счётчик
    connect(m_watchedSpin, &QSpinBox::valueChanged, this,
            [this](int value) {
                if (m_progress && m_card && m_card->episodes() > 0)
                {
                    m_progress->setValue(
                        qBound(0, value, m_card->episodes()));
                }
            });

    m_watchedSuffix = makeText(QString(), infoWidget,
                               Theme::Color::TextSecondary(),
                               Theme::Size::FontM);
    m_watchedSuffix->setWordWrap(false);
    m_watchedSuffix->setMaximumWidth(QWIDGETSIZE_MAX);
    m_watchedSuffix->hide();
    watchedRow->addWidget(m_watchedSuffix);

    watchedRow->addStretch();

    // ---------- Дата просмотра ----------
    auto *dateRow = new QHBoxLayout();
    dateRow->setContentsMargins(0, 0, 0, 0);
    dateRow->setSpacing(8);

    m_watchedDateLabel = makeText(QString(), infoWidget,
                                  Theme::Color::TextSecondary(),
                                  Theme::Size::FontM);
    m_watchedDateLabel->setWordWrap(false);
    dateRow->addWidget(m_watchedDateLabel);

    m_watchedDateEdit = new QDateEdit(infoWidget);
    m_watchedDateEdit->setCalendarPopup(true);
    m_watchedDateEdit->setDisplayFormat("dd.MM.yyyy");
    m_watchedDateEdit->setFixedHeight(34);
    m_watchedDateEdit->setMinimumWidth(150);
    m_watchedDateEdit->setStyleSheet(
        QString("QDateEdit {"
                "    background-color: %1;"
                "    color: %2;"
                "    border: 1px solid %3;"
                "    border-radius: %4px;"
                "    padding: 4px 8px;"
                "    font-size: %5px;"
                "}")
            .arg(Theme::Color::InputBg(),
                 Theme::Color::TextPrimary(),
                 Theme::Color::Border(),
                 QString::number(Theme::Size::RadiusMedium),
                 QString::number(Theme::Size::FontM)));

    // Пустое значение показываем как «не указана»
    // Календарь тоже в стиле приложения (иначе в тёмной теме цифры чёрные)
    if (QCalendarWidget *calendar = m_watchedDateEdit->calendarWidget())
    {
        calendar->setStyleSheet(Theme::calendarStyle());

        // Шапка с днями недели рисуется палитрой, а не стилями
        QPalette palette = calendar->palette();
        palette.setColor(QPalette::Button,
                         QColor(Theme::Color::Surface()));
        palette.setColor(QPalette::ButtonText,
                         QColor(Theme::Color::TextSecondary()));
        palette.setColor(QPalette::Window,
                         QColor(Theme::Color::InputBg()));
        palette.setColor(QPalette::WindowText,
                         QColor(Theme::Color::TextPrimary()));
        palette.setColor(QPalette::Base,
                         QColor(Theme::Color::InputBg()));
        palette.setColor(QPalette::Text,
                         QColor(Theme::Color::TextPrimary()));
        palette.setColor(QPalette::Highlight,
                         QColor(Theme::Color::AccentBlue()));
        palette.setColor(QPalette::HighlightedText, QColor(Qt::white));

        // Шапка дней недели рисуется палитрой календаря — задаём все
        // «светлые» роли тёмными, чтобы полоса не оставалась белой
        const QColor surface(Theme::Color::Surface());
        const QColor border(Theme::Color::Border());

        palette.setColor(QPalette::AlternateBase, surface);
        palette.setColor(QPalette::Light,  surface);
        palette.setColor(QPalette::Midlight, surface);
        palette.setColor(QPalette::Mid,    border);
        palette.setColor(QPalette::Dark,   surface);
        palette.setColor(QPalette::Shadow, border);
        palette.setColor(QPalette::ToolTipBase, surface);
        palette.setColor(QPalette::ToolTipText,
                         QColor(Theme::Color::TextSecondary()));

        calendar->setPalette(palette);

        // Шапка с днями недели — отдельный виджет, ему нужна своя палитра
        if (auto *header = calendar->findChild<QHeaderView*>())
        {
            QPalette headerPalette = header->palette();
            headerPalette.setColor(QPalette::Button,
                                   QColor(Theme::Color::Surface()));
            headerPalette.setColor(QPalette::Window,
                                   QColor(Theme::Color::Surface()));
            headerPalette.setColor(QPalette::ButtonText,
                                   QColor(Theme::Color::TextSecondary()));
            headerPalette.setColor(QPalette::WindowText,
                                   QColor(Theme::Color::TextSecondary()));
            header->setPalette(headerPalette);

            header->setStyleSheet(
                QString("QHeaderView::section {"
                        "    background-color: %1;"
                        "    color: %2;"
                        "    border: none;"
                        "    padding: 4px;"
                        "}")
                    .arg(Theme::Color::Surface(),
                         Theme::Color::TextSecondary()));
        }

        // И текст шапки — на случай, если палитра не применилась
        QTextCharFormat headerFormat;
        headerFormat.setForeground(QColor(Theme::Color::TextSecondary()));
        calendar->setHeaderTextFormat(headerFormat);
    }

    m_watchedDateEdit->setSpecialValueText(QStringLiteral("не указана"));
    m_watchedDateEdit->setMinimumDate(QDate(1900, 1, 1));
    m_watchedDateEdit->setMaximumDate(QDate(2999, 1, 1));
    m_watchedDateEdit->setDate(m_watchedDateEdit->minimumDate());
    m_watchedDateEdit->hide();

    dateRow->addWidget(m_watchedDateEdit);
    m_watchedDateEdit->hide();

    auto *clearDateButton = new QPushButton("Убрать", infoWidget);
    clearDateButton->setObjectName(QStringLiteral("ClearWatchedDate"));
    clearDateButton->setCursor(Qt::PointingHandCursor);
    clearDateButton->setFocusPolicy(Qt::NoFocus);
    clearDateButton->setFixedHeight(34);
    clearDateButton->setStyleSheet(
        QString("QPushButton {"
                "    color: %1;"
                "    background-color: transparent;"
                "    border: 1px solid %2;"
                "    border-radius: %3px;"
                "    padding: 4px 10px;"
                "    font-size: %4px;"
                "}"
                "QPushButton:hover { background-color: %5; }")
            .arg(Theme::Color::TextSecondary(),
                 Theme::Color::Border(),
                 QString::number(Theme::Size::RadiusMedium),
                 QString::number(Theme::Size::FontS),
                 Theme::Color::SurfaceHover()));

    // Как только дату поменяли — это уже не «убрано»
    connect(m_watchedDateEdit, &QDateEdit::dateChanged, this,
            [this](const QDate &) { m_watchedDateCleared = false; });

    connect(clearDateButton, &QPushButton::clicked, this, [this]() {
        if (m_watchedDateEdit)
        {
            m_watchedDateCleared = true;
            m_watchedDateEdit->setDate(m_watchedDateEdit->minimumDate());
        }
    });

    clearDateButton->hide();
    dateRow->addWidget(clearDateButton);

    dateRow->addStretch();

    info->addLayout(dateRow);

    m_progress = new QProgressBar(infoWidget);
    m_progress->setRange(0, episodes > 0 ? episodes : 1);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    m_progress->setMaximumWidth(420);
    m_progress->setStyleSheet(
        QString(
            "QProgressBar {"
            "    background-color: %1;"
            "    border: none;"
            "    border-radius: 3px;"
            "}"
            "QProgressBar::chunk {"
            "    background-color: %2;"
            "    border-radius: 3px;"
            "}"
            )
            .arg(Theme::Color::Border(), Theme::Color::AccentBlue()));
    m_progress->setVisible(episodes > 0);
    watchedRow->addWidget(m_progress, 1);

    // Справа — только числа, в режиме редактирования вместо них счётчик
    m_episodesCount = new QLabel(infoWidget);
    m_episodesCount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_episodesCount->setStyleSheet(
        QString("QLabel { color: %1; font-size: %2px; font-weight: bold; }")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontM)));
    watchedRow->addWidget(m_episodesCount, 0);

    watchedRow->addWidget(m_watchedSpin, 0);

    info->addLayout(watchedRow);

    // ---------- Сюда придёт информация с Shikimori ----------
    m_statusLabel = makeText(QStringLiteral("Загрузка информации с Shikimori…"),
                             infoWidget, Theme::Color::TextMuted(),
                             Theme::Size::FontM);
    info->addWidget(m_statusLabel);

    m_detailsLayout = new QVBoxLayout();
    m_detailsLayout->setSpacing(8);
    info->addLayout(m_detailsLayout);

    info->addStretch();

    scroll->setWidget(infoWidget);

    rightColumn->addWidget(scroll, 1);

    // ---------- Кнопки ----------
    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->setSpacing(10);

    const int shikimoriId = m_card->shikimoriId();

    if (shikimoriId > 0)
    {
        m_openButton = new QPushButton("Открыть на Shikimori", m_panel);
        m_openButton->setFixedHeight(38);
        m_openButton->setCursor(Qt::PointingHandCursor);
        m_openButton->setStyleSheet(Theme::primaryButtonStyle());
        // Enter не должен открывать браузер — в правке он сохраняет
        m_openButton->setAutoDefault(false);

        connect(m_openButton, &QPushButton::clicked, this, [shikimoriId]() {
            QDesktopServices::openUrl(
                QUrl(QStringLiteral("https://shikimori.io/animes/%1")
                         .arg(shikimoriId)));
        });

        buttons->addWidget(m_openButton);
    }

    // ---------- Кнопки: обычный режим и режим правки ----------
    auto makeButton = [this](const QString &text) {
        auto *button = new QPushButton(text, m_panel);
        button->setFixedHeight(38);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(Theme::primaryButtonStyle());
        button->setAutoDefault(false);

        return button;
    };

    m_editButton = makeButton(QStringLiteral("Редактировать"));

    connect(m_editButton, &QPushButton::clicked, this, [this]() {
        setEditMode(true);
    });

    m_saveButton = makeButton(QStringLiteral("Сохранить"));

    // В режиме правки Enter = «Сохранить»
    m_saveButton->setAutoDefault(true);

    connect(m_saveButton, &QPushButton::clicked, this, [this]() {
        applyChanges();
        savePosterIfChanged();
        setEditMode(false);
    });

    m_cancelButton = makeButton(QStringLiteral("Отмена"));
    m_cancelButton->setStyleSheet(secondaryButtonStyle());

    connect(m_cancelButton, &QPushButton::clicked, this, [this]() {
        // Значения вернутся из карточки при выходе из режима правки
        setEditMode(false);
    });

    buttons->addWidget(m_editButton);
    buttons->addWidget(m_saveButton);
    buttons->addWidget(m_cancelButton);
    buttons->addStretch();

    rightColumn->addLayout(buttons);

    panelLayout->addLayout(rightColumn, 1);

    centerRow->addWidget(m_panel);
    centerRow->addStretch(1);

    outer->addLayout(centerRow);
    outer->addStretch(1);

    updateView();
}

// ============================================================
// Режим редактирования
// ============================================================

// Сохраняем постер, если его меняли в редакторе
void AnimeDetailsDialog::savePosterIfChanged()
{
    if (!m_posterEditor || !m_card || !m_posterEditor->hasChanges())
        return;

    const QImage image = m_posterEditor->resultImage();

    if (image.isNull())
        return;

    const int id = m_card->shikimoriId();

    QString path;

    if (id > 0)
    {
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        buffer.close();

        // Старый постер удаляем: новый ложится на его место
        CollectionStore::removePosterFiles(id);
        path = CollectionStore::savePosterAndThumb(data, image, id);
    }
    else
    {
        // Карточка добавлена вручную (без id Shikimori): сохраняем постер
        // в ту же папку, иначе после перезапуска он бы пропадал
        QDir dir(CollectionStore::postersDir());

        if (!dir.exists())
            dir.mkpath(".");

        const QString name =
            QStringLiteral("manual_%1.png")
                .arg(QString::fromLatin1(QCryptographicHash::hash(
                    QByteArray::number(qHash(image.cacheKey())), 
                    QCryptographicHash::Md5).toHex()));

        const QString fullPath = dir.filePath(name);

        if (image.save(fullPath, "PNG"))
            path = fullPath;
    }

    m_card->setPoster(QPixmap::fromImage(image), path);

    m_posterEditor->setCard(m_card);

    emit cardChanged();
}

void AnimeDetailsDialog::setEditMode(bool edit)
{
    if (!m_card)
        return;

    m_editMode = edit;

    // Значения всегда берём из карточки: «Отмена» так же
    // возвращает прежние цифры
    if (m_watchedSpin)
    {
        m_watchedSpin->setMaximum(m_card->episodes() > 0
                                      ? m_card->episodes()
                                      : 9999);
        m_watchedSpin->setValue(m_card->airedEpisodes());
    }

    if (m_scoreSpin)
        m_scoreSpin->setValue(m_card->personalScore());

    if (m_editButton)
        m_editButton->setVisible(!edit);

    if (m_saveButton)
    {
        m_saveButton->setVisible(edit);
        // Enter в режиме правки сохраняет, в обычном — ничего не нажимает
        m_saveButton->setDefault(edit);
    }

    if (m_cancelButton)
        m_cancelButton->setVisible(edit);

    if (m_posterEditor)
        m_posterEditor->setEditing(edit);

    if (m_posterHint)
        m_posterHint->setVisible(edit);

    updateView();

    if (edit && m_watchedSpin)
    {
        m_watchedSpin->setFocus();
        m_watchedSpin->selectAll();
    }
}

void AnimeDetailsDialog::updateView()
{
    if (!m_card)
        return;

    const int episodes = m_card->episodes();
    const int watched  = m_card->airedEpisodes();
    const double personal = m_card->personalScore();

    // ---------- Просмотрено ----------
    // ---------- Дата просмотра ----------
    if (m_watchedDateLabel)
    {
        const QString stored = m_card ? m_card->watchedDate() : QString();
        const QDate parsed = QDate::fromString(stored, "yyyy-MM-dd");

        m_watchedDateLabel->setText(
            parsed.isValid()
                ? QStringLiteral("Дата просмотра: %1")
                      .arg(parsed.toString("dd.MM.yyyy"))
                : QStringLiteral("Дата просмотра: не указана"));

        m_watchedDateLabel->setVisible(!m_editMode);
    }

    if (m_watchedDateEdit)
    {
        const QString stored = m_card ? m_card->watchedDate() : QString();
        const QDate parsed = QDate::fromString(stored, "yyyy-MM-dd");

        const QSignalBlocker blocker(m_watchedDateEdit);

        // Пустая дата — показываем сегодняшнюю
        m_watchedDateEdit->setDate(parsed.isValid()
                                       ? parsed
                                       : QDate::currentDate());

        // Поле всегда показывает дату (по умолчанию сегодня), а «пусто»
        // включается только кнопкой «Убрать»
        m_watchedDateCleared = false;

        m_watchedDateEdit->setVisible(m_editMode);

        if (QPushButton *clearButton = findChild<QPushButton*>(
                QStringLiteral("ClearWatchedDate")))
        {
            clearButton->setVisible(m_editMode);
        }
    }

    if (m_episodesCount)
    {
        const QString numbers = episodes > 0
                                    ? QStringLiteral("%1/%2").arg(watched).arg(episodes)
                                    : QString::number(watched);

        m_episodesCount->setText(numbers);
        m_episodesCount->setVisible(!m_editMode);
    }

    if (m_watchedLabel)
        m_watchedLabel->setVisible(episodes > 0 || m_editMode);

    if (m_watchedSpin)
        m_watchedSpin->setVisible(m_editMode);

    if (m_watchedSuffix)
    {
        m_watchedSuffix->setText(episodes > 0
                                     ? QStringLiteral("из %1").arg(episodes)
                                     : QString());
        m_watchedSuffix->setVisible(m_editMode && episodes > 0);
    }

    // ---------- Личная оценка ----------
    if (m_personalChip)
    {
        m_personalChip->setText(
            personal > 0
                ? QStringLiteral("Моя ★ %1").arg(personal, 0, 'f', 1)
                : QStringLiteral("Моя ★ —"));

        // В обычном режиме показываем, только если оценка есть
        m_personalChip->setVisible(!m_editMode && personal > 0);
    }

    if (m_scoreSpin)
        m_scoreSpin->setVisible(m_editMode);

    // ---------- Полоска прогресса ----------
    if (m_progress)
    {
        m_progress->setVisible(episodes > 0);
        m_progress->setValue(episodes > 0 ? qBound(0, watched, episodes) : 0);
    }
}

void AnimeDetailsDialog::applyChanges()
{
    if (!m_card)
        return;

    bool changed = false;

    if (m_watchedSpin
        && m_watchedSpin->value() != m_card->airedEpisodes())
    {
        m_card->setAiredEpisodes(m_watchedSpin->value());
        changed = true;
    }

    if (m_scoreSpin
        && !qFuzzyCompare(m_scoreSpin->value() + 1.0,
                          m_card->personalScore() + 1.0))
    {
        m_card->setPersonalScore(m_scoreSpin->value());
        changed = true;
    }

    if (m_watchedDateEdit && m_card)
    {
        const QDate picked = m_watchedDateEdit->date();

        const QString value =
            (m_watchedDateCleared
             || picked == m_watchedDateEdit->minimumDate())
                ? QString()
                : picked.toString("yyyy-MM-dd");

        if (value != m_card->watchedDate())
        {
            m_card->setWatchedDate(value);
            changed = true;
        }
    }

    if (changed)
        emit cardChanged();
}

// ============================================================
// Постер: оригинал в исходном размере (thumb — как запасной)
// ============================================================

QPixmap AnimeDetailsDialog::posterPixmap(int maxWidth, int maxHeight) const
{
    if (!m_card)
        return QPixmap();

    QPixmap source;

    // Сначала оригинал — он самого лучшего качества
    const QString originalPath = m_card->posterPath();

    if (!originalPath.isEmpty() && QFile::exists(originalPath))
        source.load(originalPath);

    // Нет оригинала — берём миниатюру
    if (source.isNull() && m_card->shikimoriId() > 0)
    {
        const QString thumbPath =
            CollectionStore::thumbFilePath(m_card->shikimoriId());

        if (QFile::exists(thumbPath))
            source.load(thumbPath);
    }

    if (source.isNull())
        return QPixmap();

    const qreal dpr = devicePixelRatioF();

    QPixmap scaled = source.scaled(
        int(maxWidth * dpr), int(maxHeight * dpr),
        Qt::KeepAspectRatio,
        Qt::SmoothTransformation
        );

    scaled.setDevicePixelRatio(dpr);

    const QSizeF imageSize = scaled.deviceIndependentSize();

    // Слот постера: не меньше минимальных размеров. Иначе широкий
    // или низкий постер «сжимает» всю карточку. Недостающее место
    // закрываем серым фоном.
    const QSizeF slotMin(qMin<qreal>(300.0, maxWidth),
                         qMin<qreal>(430.0, maxHeight));

    const QSizeF slotSize(qMax(imageSize.width(), slotMin.width()),
                          qMax(imageSize.height(), slotMin.height()));

    const bool needsBackdrop =
        slotSize.width() > imageSize.width() + 0.5
        || slotSize.height() > imageSize.height() + 0.5;

    QPixmap result(int(slotSize.width() * dpr),
                   int(slotSize.height() * dpr));
    result.setDevicePixelRatio(dpr);
    result.fill(Qt::transparent);

    const QRectF slotRect(QPointF(0, 0), slotSize);

    {
        QPainter painter(&result);
        painter.setRenderHint(QPainter::Antialiasing);

        QPainterPath path;
        path.addRoundedRect(slotRect, 12, 12);

        // У маленького постера — серый фон карточки
        if (needsBackdrop)
            painter.fillPath(path, QColor(Theme::Color::InputBg()));

        painter.setClipPath(path);

        const QPointF offset((slotSize.width() - imageSize.width()) / 2.0,
                             (slotSize.height() - imageSize.height()) / 2.0);

        painter.drawPixmap(offset, scaled);

        // Тонкая обводка в цвет рамки панели
        painter.setClipping(false);

        QPainterPath border;
        border.addRoundedRect(slotRect.adjusted(0.5, 0.5, -0.5, -0.5),
                              12, 12);

        painter.setPen(QPen(QColor(Theme::Color::Border()), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(border);
    }

    return result;
}

// ============================================================
// Информация с Shikimori
// ============================================================

void AnimeDetailsDialog::fetchInfo()
{
    if (!m_network || !m_card || m_card->shikimoriId() <= 0)
    {
        if (m_statusLabel)
            m_statusLabel->hide();

        return;
    }

    const QString query = QString(
        "{ animes(ids: \"%1\", limit: 1) {"
        "    kind rating status duration episodes score"
        "    airedOn { date }"
        "    genres { id name russian kind }"
        "    studios { id name }"
        "    related { relationKind relationText anime { id name russian } }"
        "  }"
        "}"
        ).arg(m_card->shikimoriId());

    QJsonObject body;
    body["query"] = query;

    QNetworkRequest request(QUrl("https://shikimori.io/api/graphql"));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("User-Agent", "anilection/1.0");

    QNetworkReply *reply = m_network->post(
        request, QJsonDocument(body).toJson());

    // Ответ удалится в любом случае, даже если окно уже закрыли
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        onInfoLoaded(reply);
    });
}

void AnimeDetailsDialog::onInfoLoaded(QNetworkReply *reply)
{
    if (!m_statusLabel)
        return;

    if (reply->error() != QNetworkReply::NoError)
    {
        m_statusLabel->setText(
            QStringLiteral("Не удалось загрузить информацию с Shikimori"));
        return;
    }

    const QJsonArray animes =
        QJsonDocument::fromJson(reply->readAll())
            .object()
            .value("data").toObject()
            .value("animes").toArray();

    if (animes.isEmpty() || !animes.first().isObject())
    {
        m_statusLabel->setText(
            QStringLiteral("Shikimori не вернул информацию об этом аниме"));
        return;
    }

    const ShikimoriAnimeInfo info =
        ShikimoriInfo::parse(animes.first().toObject());

    fillDetails(info);
}

void AnimeDetailsDialog::fillDetails(const ShikimoriAnimeInfo &info)
{
    if (m_statusLabel)
        m_statusLabel->hide();

    if (!m_detailsLayout)
        return;

    // ---------- Тип, дата выхода, статус, рейтинг, длительность ----------
    QStringList facts;

    const QString kind = ShikimoriInfo::kindLabel(info.kind);
    if (!kind.isEmpty())
        facts << kind;

    QString date = ShikimoriInfo::formatAiredDate(info.airedOn);

    if (date.isEmpty())
        date = ShikimoriInfo::yearFromAired(info.airedOn);

    if (!date.isEmpty())
        facts << date;

    const QString status = ShikimoriInfo::statusLabel(info.status);
    if (!status.isEmpty())
        facts << status;

    const QString rating = ShikimoriInfo::ratingLabel(info.rating);
    if (!rating.isEmpty())
        facts << rating;

    if (info.duration > 0)
        facts << QStringLiteral("%1 мин/эп.").arg(info.duration);

    if (m_factsLabel && !facts.isEmpty())
    {
        m_factsLabel->setText(facts.join(QStringLiteral(" · ")));
        m_factsLabel->show();
    }

    // ---------- Жанры, темы, аудитория ----------
    auto addChipsSection = [this](const QString &caption,
                                  const QStringList &items)
    {
        if (items.isEmpty())
            return;

        m_detailsLayout->addWidget(makeCaption(caption, m_panel));
        m_detailsLayout->addWidget(makeChips(items, m_panel));
    };

    addChipsSection(QStringLiteral("ЖАНРЫ"), info.genres);
    addChipsSection(QStringLiteral("ТЕМЫ"), info.themes);
    addChipsSection(QStringLiteral("АУДИТОРИЯ"), info.demographics);

    // ---------- Студии ----------
    if (!info.studios.isEmpty())
    {
        m_detailsLayout->addWidget(makeCaption(QStringLiteral("СТУДИИ"),
                                               m_panel));
        m_detailsLayout->addWidget(makeChips(info.studios, m_panel));
    }

    // ---------- Связанные аниме ----------
    if (!info.related.isEmpty())
    {
        m_detailsLayout->addWidget(
            makeCaption(QStringLiteral("СВЯЗАННЫЕ"), m_panel));

        int shown = 0;

        for (const ShikimoriRelated &related : info.related)
        {
            if (shown >= 8)
                break;

            const QString name = related.russianName.trimmed().isEmpty()
                                     ? related.name
                                     : related.russianName;

            if (name.isEmpty())
                continue;

            // Название — обычным цветом, тип связи — мелкой серой подписью
            QString text =
                QStringLiteral("<span style=\"color:%1;\">•</span>&nbsp;")
                    .arg(Theme::Color::TextMuted());

            text += name.toHtmlEscaped();

            if (!related.relationText.isEmpty())
            {
                text += QStringLiteral(
                            "&nbsp;<span style=\"color:%1;\">·</span>&nbsp;"
                            "<span style=\"color:%1; font-size:%2px;"
                            " font-style: italic;\">%3</span>")
                            .arg(Theme::Color::TextMuted())
                            .arg(Theme::Size::FontXS)
                            .arg(related.relationText.toUpper()
                                     .toHtmlEscaped());
            }

            auto *label = new QLabel(text, m_panel);
            label->setTextFormat(Qt::RichText);
            label->setWordWrap(true);
            label->setMaximumWidth(420);
            label->setStyleSheet(
                QString("font-size: %1px; color: %2;")
                    .arg(Theme::Size::FontS)
                    .arg(Theme::Color::TextPrimary()));

            m_detailsLayout->addWidget(label);

            ++shown;
        }
    }
}

// ============================================================
// Оригинальное название: скрыто, открывается кликом по названию
// ============================================================

void AnimeDetailsDialog::updateTitleText()
{
    if (!m_titleLabel)
        return;

    if (m_titleBase.isEmpty())
    {
        m_titleLabel->hide();
        return;
    }

    if (!m_originalLabel)
    {
        m_titleLabel->setText(m_titleBase);
        return;
    }

    // Маленький треугольник подсказывает, что название кликабельно
    m_titleLabel->setText(
        QStringLiteral(
            "%1&nbsp;&nbsp;<span style=\"color:%2; font-weight: normal;"
            " font-size:%3px;\">%4</span>")
            .arg(m_titleBase.toHtmlEscaped(),
                 Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontXL),
                 m_originalShown ? QStringLiteral("▴")
                                 : QStringLiteral("▾")));
}

void AnimeDetailsDialog::setOriginalShown(bool shown)
{
    if (!m_originalLabel)
        return;

    m_originalShown = shown;
    m_originalLabel->setVisible(shown);

    if (m_titleLabel)
    {
        m_titleLabel->setToolTip(shown
                                     ? "Скрыть оригинальное название"
                                     : "Показать оригинальное название");
    }

    updateTitleText();
}

bool AnimeDetailsDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_titleLabel && event->type() == QEvent::MouseButtonRelease)
    {
        setOriginalShown(!m_originalShown);
        return true;
    }

    return QDialog::eventFilter(watched, event);
}

// ============================================================
// Затемнение, клик по краям и Escape
// ============================================================

void AnimeDetailsDialog::paintEvent(QPaintEvent *event)
{
    QDialog::paintEvent(event);

    QPainter painter(this);
    painter.fillRect(rect(), QColor(0, 0, 0, 185));
}

void AnimeDetailsDialog::mousePressEvent(QMouseEvent *event)
{
    // Клик мимо панели — закрываем
    if (m_panel && !m_panel->geometry().contains(event->pos()))
    {
        reject();
        return;
    }

    QDialog::mousePressEvent(event);
}

void AnimeDetailsDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape)
    {
        // В режиме правки Escape сначала отменяет изменения
        if (m_editMode)
        {
            setEditMode(false);
            return;
        }

        reject();
        return;
    }

    QDialog::keyPressEvent(event);
}
