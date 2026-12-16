#include "mainwindow.h"

#include "addanimedialog.h"
#include "animedetailsdialog.h"
#include "animecardwidget.h"
#include "animelistview.h"
#include "categorywidget.h"
#include "filterpanel.h"
#include "flowlayout.h"
#include "foldercardwidget.h"
#include "listdropbutton.h"
#include "syncstatuspopup.h"
#include "statsspinner.h"
#include "secrets.h"
#include "shikimoriauth.h"
#include "shikimorirates.h"
#include "theme.h"
#include "inputdialog.h"
#include "animations.h"
#include "multidrag.h"
#include "settingsdialog.h"

#include <algorithm>
#include <QUuid>
#include <QStyle>
#include <QTime>
#include <QCryptographicHash>
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QNetworkReply>
#include <QSignalBlocker>
#include <QCloseEvent>
#include <QEvent>
#include <QShowEvent>
#include <QColor>
#include <QDir>
#include <QDialog>
#include <QFileDialog>
#include <QGuiApplication>
#include <QGraphicsOpacityEffect>
#include <QHash>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QDropEvent>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QProgressDialog>
#include <QToolButton>
#include <QAction>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QSet>
#include <QShortcut>
#include <QStackedWidget>
#include <QPointer>
#include <QEasingCurve>
#include <functional>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QSettings>
#include <QResizeEvent>

#include <utility>

// ============================================================
// Конструктор / деструктор
// ============================================================

// ============================================================
// Плавная анимация размера
// ============================================================

SizeAnimator::SizeAnimator(QWidget *widget, Mode mode, QObject *parent)
    : QObject(parent)
    , m_widget(widget)
    , m_mode(mode)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(Anim::frameInterval());

    QObject::connect(&m_timer, &QTimer::timeout, this, [this]() { step(); });
}

void SizeAnimator::start(int from, int to, int duration,
                         std::function<void()> onFinished)
{
    if (!m_widget)
        return;

    // Если предыдущая анимация не успела закончиться — доводим её
    // завершение, чтобы не оставить раскладку замороженной
    if (m_onFinished)
    {
        auto previous = m_onFinished;
        m_onFinished = nullptr;
        previous();
    }

    m_from       = from;
    m_to         = to;
    m_duration   = qMax(1, duration);
    m_onFinished = std::move(onFinished);

    apply(from);

    m_clock.restart();
    m_timer.setInterval(Anim::frameInterval());
    m_timer.start();
    step();
}

void SizeAnimator::setStepCallback(std::function<void()> callback)
{
    m_onStep = std::move(callback);
}

void SizeAnimator::setEasing(QEasingCurve::Type type)
{
    m_easingType = type;
}

void SizeAnimator::apply(int value)
{
    if (!m_widget)
        return;

    switch (m_mode)
    {
    case FixedWidth:
        m_widget->setFixedWidth(value);
        break;

    case MaxHeight:
        m_widget->setMinimumHeight(0);
        m_widget->setMaximumHeight(value);
        break;

    case ResizeHeight:
    {
        QRect g = m_widget->geometry();
        g.setHeight(value);
        m_widget->setGeometry(g);
        break;
    }
    }
}

void SizeAnimator::step()
{
    if (!m_widget)
    {
        m_timer.stop();
        return;
    }

    const qreal t = qBound(qreal(0.0),
                           qreal(m_clock.elapsed()) / m_duration,
                           qreal(1.0));

    const qreal eased = QEasingCurve(m_easingType).valueForProgress(t);

    apply(qRound(m_from + (m_to - m_from) * eased));

    if (m_onStep)
        m_onStep();

    if (t < 1.0)
        return;

    m_timer.stop();

    auto callback = m_onFinished;
    m_onFinished = nullptr;

    if (callback)
        callback();
}


// ============================================================
// Цвет заголовка окна (Windows 11): под основной фон приложения
// ============================================================

#ifdef Q_OS_WIN
#include <windows.h>

namespace {

void applyCaptionColor(QWidget *window)
{
    if (!window)
        return;

    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");

    if (!dwm)
        return;

    using SetAttrFn = HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD);

    auto setAttribute = reinterpret_cast<SetAttrFn>(
        reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));

    if (!setAttribute)
    {
        FreeLibrary(dwm);
        return;
    }

    HWND hwnd = reinterpret_cast<HWND>(window->winId());

    // Тёмный заголовок
    BOOL dark = TRUE;
    setAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */,
                 &dark, sizeof(dark));

    // Цвет заголовка — как основной фон приложения
    const QColor background(Theme::Color::Background());

    COLORREF caption = RGB(background.red(), background.green(), background.blue());

    setAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));

    // Цвет текста заголовка
    COLORREF text = RGB(230, 230, 236);
    setAttribute(hwnd, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof(text));

    FreeLibrary(dwm);
}

} // namespace
#endif




// ============================================================
// Подсветка под курсором
// ============================================================
//
// Qt иногда не присылает Enter виджету, оказавшемуся под мышью
// (например, после скрытия оверлея рамки выделения). Поэтому ведём
// наведение сами: на каждом движении мыши находим виджет под курсором,
// снимаем подсветку с предыдущего и включаем у текущего.

class HoverTracker : public QObject
{
public:
    explicit HoverTracker(QObject *parent = nullptr)
        : QObject(parent)
    {
        // Реагируем на движение мыши сразу (отзывчиво), а таймер —
        // страховка на случай, если событие съел другой фильтр.
        if (qApp)
            qApp->installEventFilter(this);

        m_timer.setInterval(40);

        connect(&m_timer, &QTimer::timeout, this, [this]() {
            if (!QApplication::activeWindow())
            {
                m_lastPos = QPoint(-1, -1);
                return;
            }

            const QPoint pos = QCursor::pos();

            if (pos != m_lastPos)
            {
                m_lastPos = pos;
                updateHover();
            }
        });

        m_timer.start();
    }

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        const QEvent::Type type = event->type();

        if (type == QEvent::MouseButtonRelease)
        {
            // После перетаскивания/нажатия возвращаем подсветку
            QTimer::singleShot(0, this, [this]() { updateHover(); });
            return QObject::eventFilter(obj, event);
        }

        if ((type == QEvent::MouseMove || type == QEvent::Enter
             || type == QEvent::Leave) && QApplication::activeWindow())
        {
            const QPoint pos = QCursor::pos();

            if (pos != m_lastPos || type != QEvent::MouseMove)
            {
                m_lastPos = pos;
                updateHover();
            }
        }

        return QObject::eventFilter(obj, event);
    }

public:

private:
    // Подсветка управляется своим свойством apphover, а не Qt-шным :hover:
    // Qt иногда «сбрасывает» :hover, и кнопка остаётся без подсветки.
    static void applyHover(QWidget *w, bool on)
    {
        if (!w)
            return;

        if (w->property("apphover").toBool() == on)
            return;

        // Если у виджета свой стиль без правил apphover (например, его
        // переустановили уже после запуска) — дополняем его на лету
        if (on && !w->styleSheet().isEmpty()
            && !w->styleSheet().contains(QLatin1String("[apphover=")))
        {
            w->setStyleSheet(Theme::withHoverProperty(w->styleSheet()));
        }

        w->setProperty("apphover", on);
        w->style()->unpolish(w);
        w->style()->polish(w);
        w->update();
    }

    static bool isHoverable(QWidget *w)
    {
        if (!w)
            return false;

        if (qobject_cast<QAbstractButton*>(w))
            return true;

        return w->inherits("ListDropButton");
    }

    void updateHover()
    {
        // Во время перетаскивания/нажатия подсветку не трогаем: лишняя
        // переполировка стилей карточек тормозила перенос
        if (QApplication::mouseButtons() != Qt::NoButton)
            return;

        QWidget *under = QApplication::widgetAt(QCursor::pos());

        while (under && under->testAttribute(Qt::WA_TransparentForMouseEvents))
            under = under->parentWidget();

        // Следим только за кнопками: карточки/подложки подсвечивает сам Qt,
        // а их переполировка — самая дорогая операция
        while (under && !isHoverable(under))
            under = under->parentWidget();

        if (under == m_hovered)
            return;

        applyHover(m_hovered, false);
        m_hovered = under;
        applyHover(m_hovered, true);
    }

    QTimer m_timer;
    QPoint m_lastPos = QPoint(-1, -1);
    QPointer<QWidget> m_hovered;
};

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("anilection");

    // Размер окна подгоняем под экран: при увеличенном масштабе
    // прежние 1200x700 могли не влезть
    const QScreen *screen = QGuiApplication::primaryScreen();
    const QRect available = screen
                                ? screen->availableGeometry()
                                : QRect(0, 0, 1200, 700);

    const int windowWidth  = qMin(1200, qMax(900, available.width()  - 80));
    const int windowHeight = qMin(700,  qMax(560, available.height() - 80));

    // Восстанавливаем прежний размер/положение окна
    bool geometryRestored = false;

    {
        QSettings geometrySettings;
        const QByteArray savedGeometry =
            geometrySettings.value("settings/windowGeometry").toByteArray();

        if (!savedGeometry.isEmpty())
            geometryRestored = restoreGeometry(savedGeometry);
    }

    if (!geometryRestored)
        resize(windowWidth, windowHeight);
    setMinimumSize(qMin(800, windowWidth), qMin(500, windowHeight));

    // Применяем базовый стиль окна
    setStyleSheet(Theme::mainWindowStyle());

    QWidget *central = new QWidget(this);
    central->setObjectName("CentralWidget");
    setCentralWidget(central);

    QHBoxLayout *mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // --------------------------------------------------------
    // ЛЕВАЯ ПАНЕЛЬ
    // --------------------------------------------------------

    QWidget *leftPanel = new QWidget();
    m_leftPanel = leftPanel;
    leftPanel->setObjectName("SideBar");
    leftPanel->setFixedWidth(260);
    leftPanel->setStyleSheet(Theme::sideBarStyle());

    QVBoxLayout *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(20, 25, 20, 20);
    leftLayout->setSpacing(8);

    // ---------- Кнопка настроек (минималистичная) ----------
    m_settingsButton = new QPushButton("⚙");
    m_settingsButton->setFixedSize(26, 26);
    m_settingsButton->setToolTip("Настройки");
    m_settingsButton->setCursor(Qt::PointingHandCursor);
    // Кнопка только для мыши: без рамки фокуса она выглядит чище
    m_settingsButton->setFocusPolicy(Qt::NoFocus);
    m_settingsButton->setStyleSheet(
        QString(
            "QPushButton {"
            "    color: %1;"
            "    background: transparent;"
            "    border: none;"
            "    border-radius: %2px;"
            "    font-size: 15px;"
            "    padding: 0px;"
            "}"
            "QPushButton:hover {"
            "    color: %3;"
            "    background-color: %4;"
            "}"
            "QPushButton:pressed {"
            "    background-color: %5;"
            "}"
            )
            .arg(Theme::Color::TextMuted(),
                 QString::number(Theme::Size::RadiusMedium),
                 Theme::Color::TextPrimary(),
                 Theme::Color::SurfaceHover(),
                 Theme::Color::SurfaceActive())
        );

    connect(m_settingsButton, &QPushButton::clicked, this, [this]() {
        SettingsDialog dlg(this);

        // Экспорт и импорт делает главное окно: только оно знает
        // про списки, категории и папки
        connect(&dlg, &SettingsDialog::exportRequested, this, [this, &dlg]() {
            exportCollectionInteractive(&dlg);
        });

        connect(&dlg, &SettingsDialog::importRequested, this, [this, &dlg]() {
            importCollectionInteractive(&dlg);
        });

        connect(&dlg, &SettingsDialog::refreshPostersRequested, this,
                [this, &dlg]() {
                    refreshPostersInteractive(&dlg);
                });

        connect(&dlg, &SettingsDialog::fullscreenChanged, this,
                [this](bool on) { setFullScreenMode(on); });

        Anim::showDialog(&dlg);
    });

    // ---------- Шапка сайдбара: название + настройки ----------
    QLabel *collectionTitle = new QLabel("Anime Collection");
    collectionTitle->setStyleSheet(Theme::sideBarTitleStyle());

    QHBoxLayout *titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(4);

    titleRow->addWidget(collectionTitle);
    titleRow->addStretch(1);
    titleRow->addWidget(m_settingsButton, 0, Qt::AlignTop);

    leftLayout->addLayout(titleRow);

    m_listsContainer = new QWidget();
    m_listsLayout = new QVBoxLayout(m_listsContainer);
    m_listsLayout->setContentsMargins(0, 0, 0, 0);
    m_listsLayout->setSpacing(8);

    // Кнопка «+ Новый список» живёт в конце списков и едет вместе с ними
    m_newListButton = new QPushButton("+ Новый список");
    m_newListButton->setFocusPolicy(Qt::NoFocus);
    m_newListButton->setCursor(Qt::PointingHandCursor);
    m_newListButton->setStyleSheet(Theme::newListButtonStyle());
    m_listsLayout->addWidget(m_newListButton);

    // Без этого растяжки контейнер распределяет пустое место между
    // списками, и расстояние между ними становится огромным
    m_listsLayout->addStretch(1);

    // Списков может быть много — прокручиваем их колесом
    m_listsScroll = new QScrollArea(this);
    m_listsScroll->setWidgetResizable(true);
    m_listsScroll->setFrameShape(QFrame::NoFrame);
    m_listsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listsScroll->setWidget(m_listsContainer);
    m_listsScroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }");
    m_listsScroll->viewport()->setStyleSheet("background: transparent;");

    leftLayout->addWidget(m_listsScroll, 1);

    mainLayout->addWidget(leftPanel);

    // ---------- Кнопка входа в Shikimori ----------
    m_authButton = new QPushButton("Войти в Shikimori");
    m_authButton->setFixedHeight(40);
    m_authButton->setCursor(Qt::PointingHandCursor);
    m_authButton->setStyleSheet(Theme::authButtonStyle());
    leftLayout->addWidget(m_authButton);
    QSettings settings;
    Anim::setEnabled(settings.value("settings/animations", true).toBool());
    Anim::setFrameRate(settings.value("settings/animationsFps", 170).toInt());

    // ---------- Кнопка синхронизации ----------
    m_syncButton = new QPushButton("Синхронизировать");
    m_syncButton->setToolTip("Синхронизировать с Shikimori");
    m_syncButton->setFixedHeight(40);
    m_syncButton->setCursor(Qt::PointingHandCursor);
    m_syncButton->setEnabled(false);
    m_syncButton->setStyleSheet(
        QString("QPushButton {"
                "    color: white;"
                "    background: transparent;"
                "    border: none;"
                "    padding: 8px 0px 8px 30px;"
                "    font-size: %1px;"
                "    text-align: center;"
                "}"
                "QPushButton:disabled {"
                "    color: %2;"
                "}")
            .arg(QString::number(Theme::Size::FontM),
                 Theme::Color::TextDisabled()));

    // Шестерёнка встроена в правый край кнопки синхронизации.
    // Открывает панель с галочками (не меню: галочки не закрывают её)
    auto *statusButton = new QToolButton(this);
    statusButton->setText(QString::fromUtf8("⚙"));
    statusButton->setToolTip("Что синхронизировать");
    statusButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    statusButton->setCursor(Qt::PointingHandCursor);
    statusButton->setFixedSize(30, 32);
    statusButton->setStyleSheet(
        QString("QToolButton {"
                "    color: %1;"
                "    background: transparent;"
                "    border: none;"
                "    border-radius: 8px;"
                "    font-size: 17px;"
                "}"
                "QToolButton:hover {"
                "    background-color: rgba(255, 255, 255, 40);"
                "}")
            .arg(QStringLiteral("#dfe7f5")));

    loadSyncStatuses();

    m_statusPopup = new SyncStatusPopup(this);
    m_statusPopup->setStatuses(m_syncStatuses);

    connect(m_statusPopup, &SyncStatusPopup::statusesChanged, this,
            [this](const QSet<QString> &statuses) {
        m_syncStatuses = statuses;
        saveSyncStatuses();
    });


    connect(statusButton, &QToolButton::clicked, this,
            [this, statusButton]() {
        showStatusPopupAt(statusButton, false);
    });

    // Общая «капсула»: кнопка и шестерёнка выглядят одной кнопкой
    auto *syncBar = new QWidget(this);
    syncBar->setObjectName("SyncBar");
    syncBar->setStyleSheet(
        QString("#SyncBar {"
                "    background-color: %1;"
                "    border: 1px solid %2;"
                "    border-radius: %3px;"
                "}"
                "#SyncBar:hover { background-color: %4; }")
            .arg(Theme::Color::AccentBlue(),
                 Theme::Color::AccentBlueHover(),
                 QString::number(Theme::Size::RadiusMedium),
                 Theme::Color::AccentBlueHover()));

    auto *syncLayout = new QHBoxLayout(syncBar);
    syncLayout->setContentsMargins(0, 0, 3, 0);
    syncLayout->setSpacing(0);
    syncLayout->addWidget(m_syncButton, 1);
    syncLayout->addWidget(statusButton, 0, Qt::AlignVCenter);

    leftLayout->addWidget(syncBar);

    // ---------- Менеджеры ----------
    m_network = new QNetworkAccessManager(this);
    m_auth    = new ShikimoriAuth(this);

    // Нужны не только для входа, но и для обновления токена (refresh)
    m_auth->setClientCredentials(secrets::SHIKIMORI_CLIENT_ID,
                                 secrets::SHIKIMORI_CLIENT_SECRET);

    // ---------- Отложенное сохранение ----------
    // Любое изменение просит сохранение, но пишем файл не чаще,
    // чем раз в 250 мс — иначе импорт сотни карточек делал бы
    // сотню полных записей collection.json
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(600);

    connect(m_saveTimer, &QTimer::timeout,
            this, &MainWindow::saveCollection);

    // ---------- Сигналы авторизации ----------
    connect(m_syncButton, &QPushButton::clicked,
            this, &MainWindow::syncWithShikimori);

    // Токен мог сохраниться с прошлого запуска — подтягиваем ник и аватар
    if (m_auth && m_auth->isAuthenticated())
    {
        QTimer::singleShot(600, this, [this]() {
            if (m_auth && m_auth->isAuthenticated())
                m_auth->refreshUserInfo();
        });
    }

    // Вошли — обновим и статистику, если она открыта
    if (m_auth)
    {
        connect(m_auth, &ShikimoriAuth::authenticated, this,
                [this](const QString &) {
            if (m_statsPage && m_statsPage->isVisible())
                refreshStatistics();
        });
    }

    connect(m_authButton, &QPushButton::clicked, this, [this]() {
        m_auth->startAuthFlow(
            secrets::SHIKIMORI_CLIENT_ID,
            secrets::SHIKIMORI_CLIENT_SECRET
            );
    });

    connect(m_auth, &ShikimoriAuth::authenticated, this,
            [this](const QString &username) {
                if (m_authButton)
                {
                    m_authButton->setText(
                        username.isEmpty()
                            ? "Вы вошли в Shikimori"
                            : "Вы вошли как: " + username
                        );
                    m_authButton->setEnabled(false);
                }

                setSyncBusy(false);
            });

    connect(m_auth, &ShikimoriAuth::authFailed, this,
            [this](const QString &error) {
                QMessageBox::warning(this, "Ошибка авторизации", error);
            });

    // Токен больше не обновляется: возвращаем интерфейс в состояние
    // «не авторизован», чтобы можно было снова нажать «Войти»
    connect(m_auth, &ShikimoriAuth::sessionExpired, this,
            [this](const QString &message) {
                m_syncInProgress = false;
                m_syncTargetList = nullptr;

                if (m_authButton)
                {
                    m_authButton->setText("Войти в Shikimori");
                    m_authButton->setEnabled(true);
                }

                setSyncBusy(false);

                QMessageBox::warning(this, "Shikimori", message);
            });

    // --------------------------------------------------------
    // ПРАВАЯ ПАНЕЛЬ
    // --------------------------------------------------------

    QWidget *rightPanel = new QWidget();
    rightPanel->setObjectName("RightPanel");
    rightPanel->setStyleSheet(Theme::rightPanelStyle());

    QVBoxLayout *rightLayout = new QVBoxLayout(rightPanel);
    // Слева оставляем полосу под треугольник сворачивания панели списков
    rightLayout->setContentsMargins(38, 25, 30, 25);
    rightLayout->setSpacing(8);

    m_pageTitle = new QLabel("");
    m_pageTitle->setStyleSheet(Theme::pageTitleStyle());
    rightLayout->addWidget(m_pageTitle);

    m_searchBox = new QLineEdit();
    m_searchBox->setPlaceholderText("Поиск по текущему списку...");
    m_searchBox->setClearButtonEnabled(true);
    m_searchBox->setStyleSheet(Theme::lineEditStyle());

    // Поиск + кнопка фильтров в одной строке (одинаковой высоты)
    const int searchRowHeight = 40;

    m_searchBox->setFixedHeight(searchRowHeight);

    QHBoxLayout *searchRow = new QHBoxLayout();
    searchRow->setSpacing(8);
    searchRow->addWidget(m_searchBox, 1);

    m_filterButton = new QPushButton("Фильтр");
    m_filterButton->setFocusPolicy(Qt::NoFocus);
    m_filterButton->setFixedHeight(searchRowHeight);
    m_filterButton->setCursor(Qt::PointingHandCursor);
    m_filterButton->setStyleSheet(Theme::withHoverProperty(Theme::dialogButtonStyle()));
    m_filterButton->setToolTip("Отбор карточек по жанрам, студиям и году");

    searchRow->addWidget(m_filterButton);

    // Кнопка статистики — переключает основную область
    m_statsButton = new QPushButton("📊 Статистика");
    m_statsButton->setFocusPolicy(Qt::NoFocus);
    m_statsButton->setCursor(Qt::PointingHandCursor);
    m_statsButton->setFixedHeight(searchRowHeight);
    m_statsButton->setToolTip("Статистика коллекции и профиль Shikimori");
    m_statsButton->setStyleSheet(Theme::withHoverProperty(Theme::dialogButtonStyle()));

    connect(m_statsButton, &QPushButton::clicked, this, [this]() {
        showStatistics();
    });

    searchRow->addWidget(m_statsButton);

    rightLayout->addLayout(searchRow);

    // Всплывающая панель фильтров
    m_filterPanel = new FilterPanel(this);
    m_filterAnim = new SizeAnimator(m_filterPanel, SizeAnimator::ResizeHeight, this);

    // Иначе она покажется вместе с главным окном в левом верхнем углу
    m_filterPanel->hide();

    connect(m_filterButton, &QPushButton::clicked, this, [this]() {
        showFilterPanel();
    });

    connect(m_filterPanel, &FilterPanel::closeRequested, this,
            &MainWindow::hideFilterPanelAnimated);

    connect(m_filterPanel, &FilterPanel::changed, this, [this]() {
        AnimeListView *view = qobject_cast<AnimeListView*>(
            m_listStack->currentWidget());

        if (!view)
            return;

        if (ListEntry *entry = findEntryByView(view))
            entry->filter = m_filterPanel->state();

        updateFilterButton(view);
        applyCurrentFilters();
    });

    m_listStack = new QStackedWidget();
    rightLayout->addWidget(m_listStack, 1);

    m_statsPage = buildStatisticsPage();
    m_statsPage->hide();
    rightLayout->addWidget(m_statsPage, 1);

    {
        QSettings statsSettings;
        const bool fromShiki =
            statsSettings.value("statistics/fromShikimori", false).toBool();

        setStatsSource(fromShiki);
    }

    // ---------- Нижняя панель: объединить + синхронизировать + добавить ----------
    QHBoxLayout *bottomButtons = new QHBoxLayout();
    bottomButtons->setSpacing(10);

    m_rightPanel = rightPanel;

    m_leftAnim   = new SizeAnimator(m_leftPanel, SizeAnimator::FixedWidth, this);

    // Треугольник сворачивания левой панели со списками.
    // Живёт в правой панели, поэтому остаётся видимым, когда
    // панель списков скрыта
    m_leftToggleButton = new QPushButton(QStringLiteral("◂"), rightPanel);
    m_leftToggleButton->setFixedSize(30, 30);
    m_leftToggleButton->setCursor(Qt::PointingHandCursor);
    m_leftToggleButton->setFocusPolicy(Qt::NoFocus);
    m_leftToggleButton->setToolTip(QStringLiteral("Скрыть панель со списками"));
    m_leftToggleButton->setStyleSheet(
        QString(
            "QPushButton {"
            "    color: %1;"
            "    background: transparent;"
            "    border: none;"
            "    border-radius: %2px;"
            "    font-size: 17px;"
            "}"
            "QPushButton:hover {"
            "    color: %3;"
            "    background-color: %4;"
            "}"
            )
            .arg(Theme::Color::TextSecondary())
            .arg(QString::number(Theme::Size::RadiusMedium))
            .arg(Theme::Color::TextPrimary())
            .arg(Theme::Color::SurfaceHover()));

    connect(m_leftToggleButton, &QPushButton::clicked, this, [this]() {
        setLeftPanelCollapsed(!m_leftCollapsed);
    });

    // ---------- Кнопки окна для полноэкранного режима ----------
    // В полноэкранном режиме системная рамка скрыта, поэтому кнопки
    // «свернуть» и «закрыть» рисуем сами
    m_fullscreenButtons = new QWidget(rightPanel);
    m_fullscreenButtons->setObjectName("FullscreenButtons");

    QHBoxLayout *windowButtons = new QHBoxLayout(m_fullscreenButtons);
    windowButtons->setContentsMargins(0, 0, 0, 0);
    windowButtons->setSpacing(4);

    auto makeWindowButton = [this](const QString &text, const QString &tip) {
        auto *btn = new QPushButton(text, m_fullscreenButtons);
        btn->setFixedSize(34, 30);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(tip);
        btn->setStyleSheet(
            QString("QPushButton {"
                    "  color: %1; background: transparent; border: none;"
                    "  border-radius: %2px; font-size: 14px;"
                    "}"
                    "QPushButton:hover {"
                    "  color: %3; background-color: %4;"
                    "}")
                .arg(Theme::Color::TextSecondary())
                .arg(QString::number(Theme::Size::RadiusMedium))
                .arg(Theme::Color::TextPrimary())
                .arg(Theme::Color::SurfaceHover()));
        return btn;
    };

    QPushButton *minimizeButton = makeWindowButton(QStringLiteral("▁"),
                                                   "Свернуть окно");
    QPushButton *closeButton = makeWindowButton(QStringLiteral("✕"),
                                                "Закрыть приложение");

    // У закрытия подсветка краснее — как в обычных окнах
    closeButton->setStyleSheet(
        closeButton->styleSheet()
        + QString("QPushButton:hover { color: #ffffff;"
                  "background-color: #c0392b; }"));

    windowButtons->addWidget(minimizeButton);
    windowButtons->addWidget(closeButton);

    connect(minimizeButton, &QPushButton::clicked, this, [this]() {
        showMinimized();
    });

    connect(closeButton, &QPushButton::clicked, this, [this]() {
        close();
    });

    m_fullscreenButtons->hide();

    // Треугольник сворачивания — отдельный виджет в левом поле панели,
    // поэтому в строку кнопок он не входит и не влияет на их ширину
    m_bottomToggleButton = new QPushButton("▾", rightPanel);
    m_bottomToggleButton->setFixedSize(30, 30);
    m_bottomToggleButton->setCursor(Qt::PointingHandCursor);
    m_bottomToggleButton->setFocusPolicy(Qt::NoFocus);
    m_bottomToggleButton->setStyleSheet(
        QString(
            "QPushButton {"
            "    color: %1;"
            "    background: transparent;"
            "    border: none;"
            "    border-radius: %3px;"
            "    font-size: 17px;"
            "}"
            "QPushButton:hover {"
            "    color: %2;"
            "    background-color: %4;"
            "}"
            )
            .arg(Theme::Color::TextSecondary(),
                 Theme::Color::TextPrimary())
            .arg(QString::number(Theme::Size::RadiusMedium))
            .arg(Theme::Color::SurfaceHover()));

    connect(m_bottomToggleButton, &QPushButton::clicked, this, [this]() {
        setBottomPanelCollapsed(!m_bottomCollapsed);
    });

    m_bottomToggleButton->hide();

    // Объединение связанных аниме (сезоны, OVA) в папки
    m_mergeFoldersButton = new QPushButton("📁");
    m_mergeFoldersButton->setFocusPolicy(Qt::NoFocus);
    m_mergeFoldersButton->setFixedSize(45, 45);
    m_mergeFoldersButton->setCursor(Qt::PointingHandCursor);
    m_mergeFoldersButton->setToolTip(
        "Объединить связанные аниме (сезоны, OVA) в папки");

    // Свой компактный стиль: у dialogButtonStyle стоит min-width,
    // из-за которого кнопка растягивалась
    m_mergeFoldersButton->setStyleSheet(
        QString(
            "QPushButton {"
            "    color: %1;"
            "    background-color: %2;"
            "    border: 1px solid %3;"
            "    border-radius: %4px;"
            "    font-size: 17px;"
            "    padding: 0;"
            "}"
            "QPushButton:hover {"
            "    background-color: %5;"
            "    border: 1px solid %6;"
            "}"
            )
            .arg(Theme::Color::TextPrimary(),
                 Theme::Color::SurfaceHover(),
                 Theme::Color::Border(),
                 QString::number(Theme::Size::RadiusMedium),
                 Theme::Color::SurfaceActive(),
                 Theme::Color::BorderHover()));

    bottomButtons->addWidget(m_mergeFoldersButton);

    connect(m_mergeFoldersButton, &QPushButton::clicked, this, [this]() {
        showMergeFoldersDialog(
            qobject_cast<AnimeListView*>(m_listStack->currentWidget()));
    });

    m_syncListButton = new QPushButton("⟳  Синхронизировать список");
    m_syncListButton->setFocusPolicy(Qt::NoFocus);
    m_syncListButton->setFixedHeight(45);
    m_syncListButton->setCursor(Qt::PointingHandCursor);
    m_syncListButton->setStyleSheet(
        QString("QPushButton {"
                "    color: white;"
                "    background: transparent;"
                "    border: none;"
                "    font-size: %1px;"
                "    padding: 0px 6px 0px 14px;"
                "}")
            .arg(QString::number(Theme::Size::FontM)));

    // Шестерёнка внутри кнопки синхронизации списка
    auto *listStatusButton = new QToolButton(this);
    listStatusButton->setText(QString::fromUtf8("⚙"));
    listStatusButton->setToolTip("Что синхронизировать");
    listStatusButton->setCursor(Qt::PointingHandCursor);
    listStatusButton->setFocusPolicy(Qt::NoFocus);
    listStatusButton->setFixedSize(30, 33);
    listStatusButton->setStyleSheet(
        QString("QToolButton {"
                "    color: %1;"
                "    background: transparent;"
                "    border: none;"
                "    border-radius: 8px;"
                "    font-size: 17px;"
                "}"
                "QToolButton:hover {"
                "    background-color: rgba(255, 255, 255, 40);"
                "}")
            .arg(QStringLiteral("#dfe7f5")));

    connect(listStatusButton, &QToolButton::clicked, this,
            [this, listStatusButton]() {
        showStatusPopupAt(listStatusButton, true);
    });

    auto *listSyncBar = new QWidget(this);
    listSyncBar->setObjectName("ListSyncBar");
    listSyncBar->setStyleSheet(
        QString("#ListSyncBar {"
                "    background-color: %1;"
                "    border: 1px solid %2;"
                "    border-radius: %3px;"
                "}")
            .arg(Theme::Color::AccentBlue(),
                 Theme::Color::AccentBlueHover(),
                 QString::number(Theme::Size::RadiusMedium)));

    auto *listSyncLayout = new QHBoxLayout(listSyncBar);
    listSyncLayout->setContentsMargins(0, 0, 3, 0);
    listSyncLayout->setSpacing(0);
    listSyncLayout->addWidget(m_syncListButton, 1);
    listSyncLayout->addWidget(listStatusButton, 0, Qt::AlignVCenter);

    bottomButtons->addWidget(listSyncBar);

    m_addAnimeButton = new QPushButton("+ Добавить аниме");
    m_addAnimeButton->setFocusPolicy(Qt::NoFocus);
    m_addAnimeButton->setFixedHeight(45);
    m_addAnimeButton->setCursor(Qt::PointingHandCursor);
    m_addAnimeButton->setStyleSheet(Theme::primaryButtonStyle());

    bottomButtons->addWidget(m_addAnimeButton, 1);

    // Кнопки в отдельном контейнере: его высоту анимируем при
    // сворачивании панели
    m_bottomBar = new QWidget(rightPanel);
    m_bottomBar->setObjectName("BottomBar");
    m_bottomBar->setStyleSheet("background: transparent;");
    QVBoxLayout *bottomBarLayout = new QVBoxLayout(m_bottomBar);
    bottomBarLayout->setContentsMargins(0, 0, 0, 0);
    bottomBarLayout->setSpacing(0);
    bottomBarLayout->addLayout(bottomButtons);

    m_bottomAnim = new SizeAnimator(m_bottomBar, SizeAnimator::MaxHeight, this);

    // Треугольник переставляем на каждом кадре — так он съезжает плавно
    m_bottomAnim->setStepCallback([this]() { positionBottomToggle(); });

    rightLayout->addWidget(m_bottomBar);

    // ---------- Обработчик синхронизации списка ----------
    connect(m_syncListButton, &QPushButton::clicked, this, [this]() {
        if (m_syncInProgress)
            return;

        AnimeListView *view = qobject_cast<AnimeListView*>(
            m_listStack->currentWidget()
            );

        if (view)
            syncCurrentListWithShikimori(view);
    });

    mainLayout->addWidget(rightPanel, 1);

    // --------------------------------------------------------
    // Загрузка коллекции или дефолтные списки
    // --------------------------------------------------------

    if (!loadCollection())
    {
        addList("Просмотрено");
        addList("Смотрю");
        addList("Планирую");
        addList("Избранное");
    }

    // Запоминаем стартовое состояние — от него считаются шаги Ctrl+Z
    m_lastSnapshot = buildCollectionJson();


    // Состояние панелей запоминаем между запусками
    QSettings uiSettings;

    setBottomPanelCollapsed(
        uiSettings.value("settings/bottomPanelCollapsed", false).toBool(),
        false);

    setLeftPanelCollapsed(
        uiSettings.value("settings/leftPanelCollapsed", false).toBool(),
        false);

    // Треугольник позиционируется вручную — после первой раскладки
    QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
    QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });

    // --------------------------------------------------------
    // Сигналы главного окна
    // --------------------------------------------------------

    connect(m_addAnimeButton, &QPushButton::clicked, this, [this]() {
        AnimeListView *view = qobject_cast<AnimeListView*>(
            m_listStack->currentWidget()
            );
        addAnimeToView(view);
    });

    connect(m_newListButton, &QPushButton::clicked, this, [this]() {
        // Без диалога: создаём список в конце и сразу даём ввести имя
        const QString base = QStringLiteral("Новый список");
        QString name = base;
        int n = 2;

        while (findEntryByName(name))
            name = QString("%1 %2").arg(base).arg(n++);

        addList(name);

        ListEntry *e = findEntryByName(name);

        if (!e)
            return;

        switchToList(e->view);
        setActiveButton(e->button);

        if (m_listsScroll)
            m_listsScroll->ensureWidgetVisible(e->button);

        e->button->startInlineRename(e->name);
    });

    // ---------- Горячие клавиши: отмена и буфер обмена ----------
    auto addShortcut = [this](QKeySequence::StandardKey key,
                              const std::function<void()> &handler) {
        auto *shortcut = new QShortcut(QKeySequence(key), this);
        // Удержание клавиши не должно запускать действие несколько раз
        // подряд (иначе Ctrl+Z отменяет сразу несколько шагов)
        shortcut->setAutoRepeat(false);
        connect(shortcut, &QShortcut::activated, this, handler);
    };

    addShortcut(QKeySequence::Undo,  [this]() { undoLastAction(); });
    addShortcut(QKeySequence::Copy,  [this]() { copySelection(); });
    addShortcut(QKeySequence::Cut,   [this]() { cutSelection(); });
    addShortcut(QKeySequence::Paste, [this]() { pasteClipboard(); });

    auto *deleteShortcut = new QShortcut(QKeySequence::Delete, this);
    connect(deleteShortcut, &QShortcut::activated, this, [this]() {
        deleteSelectionOrCursor();
    });

    // ---------- Полный экран ----------
    auto *fullScreenShortcut = new QShortcut(QKeySequence(Qt::Key_F11), this);
    connect(fullScreenShortcut, &QShortcut::activated, this, [this]() {
        setFullScreenMode(!isFullScreen());
    });

    // ---------- Поиск ----------
    auto *searchShortcut = new QShortcut(QKeySequence::Find, this);
    connect(searchShortcut, &QShortcut::activated, this, [this]() {
        if (!m_searchBox)
            return;

        m_searchBox->setFocus();
        m_searchBox->selectAll();
    });

    // ---------- Новое аниме ----------
    auto *addAnimeShortcut = new QShortcut(QKeySequence("Ctrl+N"), this);
    connect(addAnimeShortcut, &QShortcut::activated, this, [this]() {
        auto *view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

        if (view)
            addAnimeToView(view);
    });

    // ---------- Новый список ----------
    auto *newListShortcut = new QShortcut(QKeySequence("Ctrl+Shift+N"), this);
    connect(newListShortcut, &QShortcut::activated, this, [this]() {
        newListInline();
    });

    // ---------- Сохранить / синхронизация ----------
    auto *saveShortcut = new QShortcut(QKeySequence::Save, this);
    connect(saveShortcut, &QShortcut::activated, this, [this]() {
        if (m_saveTimer)
            m_saveTimer->stop();

        saveCollection();
    });

    auto *syncShortcut = new QShortcut(QKeySequence("Ctrl+Shift+S"), this);
    connect(syncShortcut, &QShortcut::activated, this, [this]() {
        syncWithShikimori();
    });

    // ---------- Повтор отменённого ----------
    auto *redoShortcut = new QShortcut(QKeySequence("Ctrl+Shift+Z"), this);
    redoShortcut->setAutoRepeat(false);
    connect(redoShortcut, &QShortcut::activated, this, [this]() {
        redoLastAction();
    });

    auto *redoShortcut2 = new QShortcut(QKeySequence("Ctrl+Y"), this);
    redoShortcut2->setAutoRepeat(false);
    connect(redoShortcut2, &QShortcut::activated, this, [this]() {
        redoLastAction();
    });

    // ---------- Фильтр ----------
    auto *filterShortcut = new QShortcut(QKeySequence("Ctrl+Shift+C"), this);
    connect(filterShortcut, &QShortcut::activated, this, [this]() {
        showFilterPanel();
    });

    // ---------- Выделить всё в текущем списке ----------
    auto *selectAllShortcut = new QShortcut(QKeySequence::SelectAll, this);
    connect(selectAllShortcut, &QShortcut::activated, this, [this]() {
        auto *view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

        if (!view)
            return;

        for (CategoryWidget *cat : view->categories())
        {
            QList<QWidget*> items;

            for (AnimeCardWidget *card : cat->directCards())
                items << card;

            for (FolderCardWidget *folder : cat->folders())
                items << folder;

            cat->setMultiSelection(items);
        }
    });

    // ---------- F2 — переименовать под курсором ----------
    auto *renameShortcut = new QShortcut(QKeySequence(Qt::Key_F2), this);
    connect(renameShortcut, &QShortcut::activated, this, [this]() {
        QWidget *widget = QApplication::widgetAt(QCursor::pos());

        while (widget)
        {
            if (auto *folder = qobject_cast<FolderCardWidget*>(widget))
            {
                folder->startInlineRename();
                return;
            }

            if (auto *button = qobject_cast<ListDropButton*>(widget))
            {
                renameList(button);
                return;
            }

            if (auto *cat = qobject_cast<CategoryWidget*>(widget))
            {
                cat->startInlineRename();
                return;
            }

            widget = widget->parentWidget();
        }
    });

    // ---------- Пробел — открыть карточку под курсором ----------
    auto *spaceShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    connect(spaceShortcut, &QShortcut::activated, this, [this]() {
        QList<QWidget*> selection = currentSelection();
        QWidget *item = selection.isEmpty() ? itemUnderCursor()
                                            : selection.first();

        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
            showCardDetails(card);
    });

    // ---------- Ctrl+1..9 — список по номеру ----------
    for (int i = 0; i < 9; ++i)
    {
        auto *shortcut = new QShortcut(
            QKeySequence(QString("Ctrl+%1").arg(i + 1)), this);

        connect(shortcut, &QShortcut::activated, this, [this, i]() {
            if (i >= m_lists.size())
                return;

            ListEntry &entry = m_lists[i];

            switchToList(entry.view);
            setActiveButton(entry.button);

            if (m_listsScroll && entry.button)
                m_listsScroll->ensureWidgetVisible(entry.button);
        });
    }

    // ---------- Переключение списков ----------
    auto *nextListShortcut = new QShortcut(QKeySequence("Ctrl+Tab"), this);
    connect(nextListShortcut, &QShortcut::activated, this, [this]() {
        switchListByDelta(+1);
    });

    auto *prevListShortcut =
        new QShortcut(QKeySequence("Ctrl+Shift+Tab"), this);
    connect(prevListShortcut, &QShortcut::activated, this, [this]() {
        switchListByDelta(-1);
    });

    auto *listBackShortcut = new QShortcut(QKeySequence("Alt+Left"), this);
    connect(listBackShortcut, &QShortcut::activated, this, [this]() {
        switchListByDelta(-1);
    });

    auto *listForwardShortcut = new QShortcut(QKeySequence("Alt+Right"), this);
    connect(listForwardShortcut, &QShortcut::activated, this, [this]() {
        switchListByDelta(+1);
    });

    // Поиск с небольшой задержкой: на каждый символ сетку не перестраиваем
    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(150);

    connect(m_searchTimer, &QTimer::timeout, this, [this]() {
        applySearch(m_searchBox ? m_searchBox->text() : QString(),
                    qobject_cast<AnimeListView*>(m_listStack->currentWidget()));
    });

    connect(m_searchBox, &QLineEdit::textChanged, this,
            [this](const QString &) {
                if (m_searchTimer)
                    m_searchTimer->start();
            });

    // --------------------------------------------------------
    // Синхронизация: приём данных от ShikimoriAuth
    // --------------------------------------------------------

    connect(m_auth, &ShikimoriAuth::statsRatesReceived, this,
            [this](const QJsonArray &rates) {
                setSyncBusy(false);
                setStatsLoading(false);
                m_statsOnlyFetch = false;

                const int fresh = rates.size();

                // Обрыв через VPN иногда даёт неполный ответ: не затираем
                // хорошие данные, а один раз пробуем ещё раз
                if (m_statsRatesReady && fresh < m_statsRates.size()
                    && !m_statsRetryDone)
                {
                    m_statsRetryDone = true;

                    QTimer::singleShot(2000, this, [this]() {
                        requestStatsFromShikimori();
                    });

                    return;
                }

                if (fresh > 0)
                {
                    m_statsRates = ShikimoriRates::parse(rates);
                    m_statsRatesReady = true;
                    m_statsRetryDone = false;
                }

                if (m_statsPage && m_statsPage->isVisible())
                    refreshStatistics();
            });

    connect(m_auth, &ShikimoriAuth::statsRatesFailed, this,
            [this](const QString &error) {
                setSyncBusy(false);
                setStatsLoading(false);
                m_statsOnlyFetch = false;

                if (!m_statsRetryDone)
                {
                    m_statsRetryDone = true;

                    QTimer::singleShot(2500, this, [this]() {
                        requestStatsFromShikimori();
                    });

                    return;
                }

                if (QLabel *source = m_statsPage
                                        ? m_statsPage->findChild<QLabel*>("StatisticsSource")
                                        : nullptr)
                {
                    source->setText("Не удалось загрузить статистику Shikimori: "
                                    + error + "\nНажмите ⟳, чтобы повторить.");
                }
            });

    connect(m_auth, &ShikimoriAuth::animeListReceived, this,
            [this](const QJsonArray &rates) {
                if (m_syncTargetList)
                {
                    // Синхронизация конкретного списка
                    AnimeListView *target = m_syncTargetList;
                    m_syncTargetList = nullptr;

                    applyShikimoriRatesToList(rates, target);
                }
                else
                {
                    // Глобальная синхронизация
                    applyShikimoriRates(rates);
                }
            });

    connect(m_auth, &ShikimoriAuth::animeListFailed, this,
            [this](const QString &err) {
                m_syncInProgress = false;
                m_syncTargetList = nullptr;

                setSyncBusy(false);

                QMessageBox::warning(this, "Ошибка синхронизации", err);
            });

    // --------------------------------------------------------
    // Стартовое состояние
    // --------------------------------------------------------

    if (!m_lists.isEmpty())
    {
        switchToList(m_lists[0].view);
        setActiveButton(m_lists[0].button);
    }

    updateAllCounters();

    // Если токен уже есть — показываем это в кнопке входа
    if (m_auth->isAuthenticated() && m_authButton)
    {
        m_authButton->setText("Вы вошли в Shikimori");
        m_authButton->setEnabled(false);
    }

    // Кнопка синхронизации активна только при живом токене
    setSyncBusy(false);

    // --------------------------------------------------------
    // Масштаб интерфейса (Ctrl + / Ctrl - / Ctrl 0)
    // --------------------------------------------------------

    m_zoomPercent = qBound(70, QSettings().value("settings/zoom", 100).toInt(), 200);

    const QColor zoomBg(Theme::Color::Surface());

    m_zoomLabel = new QLabel(this);
    m_zoomLabel->setAlignment(Qt::AlignCenter);
    m_zoomLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_zoomLabel->setStyleSheet(
        QString(
            "QLabel {"
            "    background-color: rgba(%1, %2, %3, 235);"
            "    color: %4;"
            "    border: 1px solid %5;"
            "    border-radius: 14px;"
            "    padding: 7px 18px;"
            "    font-size: 15px;"
            "    font-weight: bold;"
            "}"
            )
            .arg(QString::number(zoomBg.red()),
                 QString::number(zoomBg.green()),
                 QString::number(zoomBg.blue()),
                 Theme::Color::TextPrimary(),
                 Theme::Color::Border())
        );
    m_zoomLabel->hide();

    m_zoomHideTimer = new QTimer(this);
    m_zoomHideTimer->setSingleShot(true);
    m_zoomHideTimer->setInterval(1100);

    connect(m_zoomHideTimer, &QTimer::timeout, this, [this]() {
        if (m_zoomLabel)
            Anim::fadeWidget(m_zoomLabel, 1.0, 0.0, Anim::Dur::Fast);
    });

    m_zoomApplyTimer = new QTimer(this);
    m_zoomApplyTimer->setSingleShot(true);
    m_zoomApplyTimer->setInterval(800);

    connect(m_zoomApplyTimer, &QTimer::timeout, this, []() {
        // Qt читает QT_SCALE_FACTOR только при создании приложения,
        // поэтому перезапускаемся — как при смене темы
        QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                QCoreApplication::arguments());
        qApp->quit();
    });

    const QList<QKeySequence> zoomInSequences {
        QKeySequence(QKeyCombination(Qt::CTRL | Qt::Key_Equal)),
        QKeySequence(QKeyCombination(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal)),
        QKeySequence(QKeyCombination(Qt::CTRL | Qt::Key_Plus))
    };

    for (const QKeySequence &sequence : zoomInSequences)
    {
        auto *shortcut = new QShortcut(sequence, this);
        connect(shortcut, &QShortcut::activated, this, [this]() {
            stepZoom(+1);
        });
    }

    auto *zoomOutShortcut = new QShortcut(
        QKeySequence(QKeyCombination(Qt::CTRL | Qt::Key_Minus)), this);

    connect(zoomOutShortcut, &QShortcut::activated, this, [this]() {
        stepZoom(-1);
    });

    auto *zoomResetShortcut = new QShortcut(
        QKeySequence(QKeyCombination(Qt::CTRL | Qt::Key_0)), this);

    connect(zoomResetShortcut, &QShortcut::activated, this, [this]() {
        applyZoom(100);
    });

    // Курсор сразу в поиске: можно печатать и фильтровать список,
    // а пунктирная рамка фокуса не висит на первой кнопке
    qApp->installEventFilter(new HoverTracker(qApp));

    if (m_searchBox)
        m_searchBox->setFocus();

}

MainWindow::~MainWindow()
{
}

// ============================================================
// Работа со списками
// ============================================================

void MainWindow::addList(const QString &name)
{
    if (!m_loading)
        beginUndoStep();

    AnimeListView  *view   = new AnimeListView();
    ListDropButton *button = new ListDropButton(name);

    applyButtonStyle(button, false);

    // Перед кнопкой «+ Новый список» (после неё — только stretch)
    int insertAt = m_listsLayout->indexOf(m_newListButton);

    if (insertAt < 0)
        insertAt = m_listsLayout->count();

    m_listsLayout->insertWidget(insertAt, button);
    m_listStack->addWidget(view);

    // Если панель кнопок свёрнута — новый список тоже без неё
    view->setChromeVisible(!m_bottomCollapsed);

    ListEntry entry;
    entry.name   = name;
    entry.view   = view;
    entry.button = button;
    m_lists.append(entry);

    // Новый список появляется плавно: «раскрывается» по высоте + гаснет
    if (Anim::enabled())
    {
        int naturalHeight = 44;

        for (const ListEntry &other : std::as_const(m_lists))
        {
            if (other.button && other.button != button && other.button->height() > 0)
            {
                naturalHeight = other.button->height();
                break;
            }
        }

        button->setLayoutFrozen(true);

        auto *anim = new SizeAnimator(button, SizeAnimator::MaxHeight, button);

        Anim::fadeWidget(button, 0.0, 1.0, 200);

        anim->start(0, naturalHeight, 200, [anim, button]() {
            if (button)
            {
                button->setMinimumHeight(0);
                button->setMaximumHeight(QWIDGETSIZE_MAX);
                button->setLayoutFrozen(false);
                button->refreshLabelLayout();
            }

            anim->deleteLater();
        });
    }

    // ---------- Переключение по клику ----------
    connect(button, &QPushButton::clicked, this, [this, button]() {
        ListEntry *e = findEntryByButton(button);
        if (!e)
            return;
        switchToList(e->view);
        setActiveButton(button);
    });

    // ---------- Перестановка / дропы ----------
    connect(button, &ListDropButton::itemDroppedOnList,
            this, &MainWindow::handleDropOnList);
    connect(button, &ListDropButton::listDroppedOnList,
            this, &MainWindow::handleListReorder);

    // ---------- Пачка на список ----------
    connect(button, &ListDropButton::hoveredForOpen, this,
            [this](ListDropButton *btn) {
                ListEntry *e = findEntryByButton(btn);

                if (!e)
                    return;

                // Открываем список под курсором, чтобы можно было
                // положить пачку в конкретную категорию
                switchToList(e->view);
                setActiveButton(btn);
            });

    connect(button, &ListDropButton::multiDropped, this,
            [this](ListDropButton *btn, const QList<QWidget*> &items) {
                ListEntry *e = findEntryByButton(btn);

                if (!e || !e->view)
                    return;

                moveItemsToView(e->view, items);
            });

    // ---------- Переименование в самой кнопке ----------
    connect(button, &ListDropButton::renameCommitted, this,
            [this](ListDropButton *btn, const QString &newName) {
                ListEntry *e = findEntryByButton(btn);

                if (!e)
                    return;

                const QString trimmed = newName.trimmed();

                if (trimmed.isEmpty() || trimmed == e->name)
                {
                    updateListCounter(e->view);
                    return;
                }

                e->name = trimmed;

                if (m_listStack->currentWidget() == e->view)
                    m_pageTitle->setText(trimmed);

                updateListCounter(e->view);
                saveCollection();
            });

    // ---------- Контекстное меню ----------
    button->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(button, &QWidget::customContextMenuRequested, this,
            [this, button](const QPoint &pos) {
                QMenu menu;
                QAction *renameAction = menu.addAction("Переименовать");

                QAction *copyListAction =
                    menu.addAction("Копировать список");

                ListEntry *menuEntry = findEntryByButton(button);
                const bool countOn = menuEntry ? menuEntry->showCount : true;

                QAction *countAction =
                    menu.addAction("Показывать количество аниме");
                countAction->setCheckable(true);
                countAction->setChecked(countOn);

                menu.addSeparator();

                QAction *deleteAction = menu.addAction("Удалить");

                QAction *chosen = menu.exec(button->mapToGlobal(pos));

                if (chosen == copyListAction)
                {
                    if (ListEntry *e = findEntryByButton(button))
                        copyListToClipboard(e->view);
                }
                else if (chosen == renameAction)
                {
                    renameList(button);
                }
                else if (chosen == countAction)
                {
                    ListEntry *e = findEntryByButton(button);

                    if (e)
                    {
                        e->showCount = countAction->isChecked();
                        updateListCounter(e->view);
                        saveCollection();
                    }
                }
                else if (chosen == deleteAction)
                {
                    deleteList(button);
                }
            });

    // ---------- Сигналы от AnimeListView ----------

    connect(view, &AnimeListView::addCategoryRequested, this, [this, view]() {
        QString catName = getInputText("Новая категория",
                                       "Название категории:");
        if (catName.isEmpty())
            return;
        catName = catName.trimmed();
        if (catName.isEmpty())
            return;
        if (view->categoryByName(catName))
            return;

        CategoryWidget *added = view->addCategory(catName);

        // Подводим список к новой категории, чтобы было видно, куда она
        // добавилась
        if (added)
        {
            // Ждём, пока раскладка доиграет вставку, и только потом
            // прокручиваем к новой категории
            QTimer::singleShot(240, view, [view, added]() {
                view->revealCategory(added);
            });
        }

        saveCollection();
        updateListCounter(view);
    });
    connect(view, &AnimeListView::undoBoundaryRequested, this,
            [this]() { beginUndoStep(); });

    connect(view, &AnimeListView::copyCategoryRequested, this,
            [this](CategoryWidget *cat) {
                copyCategoryToClipboard(cat);
            });

    // Переименование категории — прямо в её заголовке, без диалога
    connect(view, &AnimeListView::renameCategoryRequested, this,
            [](CategoryWidget *cat) {
                if (!cat)
                    return;

                cat->startInlineRename();
            });

    connect(view, &AnimeListView::deleteCategoryRequested, this,
            [this, view](CategoryWidget *cat) {
                if (!cat)
                    return;

                beginUndoStep();

                if (!confirmDelete(
                        "Удалить категорию",
                        QString("Удалить категорию \"%1\" вместе с карточками?")
                            .arg(cat->name())))
                {
                    return;
                }

                beginUndoStep();

                view->removeCategory(cat);
                saveCollection();
                updateListCounter(view);
            });

    connect(view, &AnimeListView::addAnimeToCategoryRequested, this,
            [this, view](CategoryWidget *cat) {
                // Добавляем сразу в ту категорию, где нажали «+»
                addAnimeToView(view, cat);
            });

    connect(view, &AnimeListView::addFolderToCategoryRequested, this,
            [this](CategoryWidget *cat, QPoint pos) {
                if (!cat)
                    return;

                QString folderName = getInputText("Новая папка",
                                                  "Название папки:");
                if (folderName.isEmpty())
                    return;
                folderName = folderName.trimmed();
                if (folderName.isEmpty())
                    return;

                FolderCardWidget *folder = new FolderCardWidget();
                folder->setName(folderName);

                int index = cat->findInsertIndex(pos);
                cat->insertFolderAt(folder, index);

                connectFolderSignals(folder, cat);

                saveCollection();
            });


    connect(view, &AnimeListView::changed, this, [this, view]() {
        updateListCounter(view);
        scheduleSave();

        // Содержимое списка изменилось (карточку вытащили из папки,
        // перенесли и т.п.) — пересчитываем поиск/фильтр, иначе папка
        // остаётся видимой, хотя уже не подходит, и раскладка «едет»
        refreshSearchForWidget(view);
    });
}

void MainWindow::switchToList(AnimeListView *view)
{
    int idx = m_listStack->indexOf(view);
    if (idx < 0)
        return;

    // Сбрасываем фильтр у списка, который покидаем: иначе карточки,
    // скрытые поиском в нём, останутся скрытыми навсегда
    AnimeListView *previous =
        qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    if (previous && previous != view)
        applySearch(QString(), previous);

    // Если открыта статистика — возвращаемся к списку
    if (m_statsPage && m_statsPage->isVisible())
    {
        m_statsPage->hide();
        m_listStack->show();
    }

    m_listStack->setCurrentIndex(idx);

    ListEntry *e = findEntryByView(view);
    if (e)
        m_pageTitle->setText(e->name);

    // Раскладку пересобираем после показа списка: если карточки
    // скрывались поиском/фильтром, пока список был невидим, в потоковой
    // раскладке могли остаться пустые места
    {
        QPointer<AnimeListView> safeView(view);

        QTimer::singleShot(0, this, [safeView]() {
            if (safeView)
                safeView->relayoutAll();
        });
    }

    // После отмены списки заполняются по мере перехода — так Ctrl+Z
    // не тормозит на всю коллекцию сразу
    if (e && m_pendingLists.contains(e->name))
    {
        const QJsonObject listObj = m_pendingLists.take(e->name);

        QJsonObject one;
        one["lists"] = QJsonArray{ listObj };

        const bool wasLoading = m_loading;
        m_loading = true;

        applyCollectionJson(one, true);

        m_loading = wasLoading;

        updateListCounter(view);
    }

    // Очищаем поле поиска без лишнего сигнала и показываем всё
    if (m_searchTimer)
        m_searchTimer->stop();

    if (m_searchBox)
    {
        const QSignalBlocker blocker(m_searchBox);
        m_searchBox->clear();
    }

    applySearch(QString(), view);

    // У каждого списка свои фильтры — кнопка показывает их число
    updateFilterButton(view);
}

void MainWindow::renameList(ListDropButton *button)
{
    beginUndoStep();

    ListEntry *e = findEntryByButton(button);
    if (!e)
        return;

    // Редактирование прямо в названии списка, без отдельного окна
    button->startInlineRename(e->name);
}

// Перенос пачки в другой список: кладём в последнюю категорию, в конец
void MainWindow::moveItemsToView(AnimeListView *view, const QList<QWidget*> &items)
{
    if (!view || items.isEmpty())
        return;

    CategoryWidget *target = nullptr;

    if (view->categories().isEmpty())
        target = view->addCategory("Разное");
    else
        target = view->categories().last();

    if (!target)
        return;

    for (QWidget *item : items)
    {
        if (!item)
            continue;

        // ---------- Карточка ----------
        if (auto *card = qobject_cast<AnimeCardWidget*>(item))
        {
            bool detached = false;

            for (ListEntry &e : m_lists)
            {
                for (CategoryWidget *cat : e.view->categories())
                {
                    for (FolderCardWidget *folder : cat->folders())
                    {
                        if (folder->cards().contains(card))
                        {
                            folder->removeCard(card);
                            detached = true;
                            break;
                        }
                    }

                    if (detached)
                        break;

                    if (cat->directCards().contains(card))
                    {
                        cat->takeCard(card);
                        detached = true;
                        break;
                    }
                }

                if (detached)
                    break;
            }

            target->addCard(card);
            continue;
        }

        // ---------- Папка ----------
        if (auto *folder = qobject_cast<FolderCardWidget*>(item))
        {
            for (ListEntry &e : m_lists)
            {
                bool detached = false;

                for (CategoryWidget *cat : e.view->categories())
                {
                    if (cat->folders().contains(folder))
                    {
                        cat->takeFolder(folder);
                        detached = true;
                        break;
                    }
                }

                if (detached)
                    break;
            }

            target->addFolder(folder);
            connectFolderSignals(folder, target);
        }
    }

    saveCollection();

    for (const ListEntry &e : std::as_const(m_lists))
        updateListCounter(e.view);
}

// Показать панель галочек рядом с кнопкой-шестерёнкой
void MainWindow::showStatusPopupAt(QWidget *anchor, bool upward)
{
    if (!anchor)
        return;

    if (!m_statusPopup)
        m_statusPopup = new SyncStatusPopup(this);

    m_statusPopup->setStatuses(m_syncStatuses);

    // Размер считаем до показа, иначе move() уходит в угол экрана
    m_statusPopup->ensurePolished();
    m_statusPopup->adjustSize();

    QSize size = m_statusPopup->sizeHint();

    if (size.isEmpty())
        size = m_statusPopup->size();

    m_statusPopup->resize(size);

    const QRect screen = anchor->screen()
                             ? anchor->screen()->availableGeometry()
                             : QRect(0, 0, 1920, 1080);

    QPoint pos;

    if (upward)
        pos = anchor->mapToGlobal(QPoint(0, -size.height() - 6));
    else
        pos = anchor->mapToGlobal(QPoint(0, anchor->height() + 6));

    // Прижимаем к экрану, чтобы панель не уезжала за край
    if (pos.x() + size.width() > screen.right())
        pos.setX(screen.right() - size.width());

    if (pos.x() < screen.left())
        pos.setX(screen.left());

    if (pos.y() < screen.top())
        pos.setY(anchor->mapToGlobal(QPoint(0, anchor->height() + 6)).y());

    if (pos.y() + size.height() > screen.bottom())
        pos.setY(anchor->mapToGlobal(QPoint(0, -size.height() - 6)).y());

    m_statusPopup->move(pos);
    m_statusPopup->show();
    m_statusPopup->raise();
}

// Создать список и сразу начать ввод имени (то же, что кнопка «+»)
void MainWindow::newListInline()
{
    const QString base = QStringLiteral("Новый список");
    QString name = base;
    int n = 2;

    while (findEntryByName(name))
        name = QString("%1 %2").arg(base).arg(n++);

    addList(name);

    ListEntry *e = findEntryByName(name);

    if (!e)
        return;

    switchToList(e->view);
    setActiveButton(e->button);

    if (m_listsScroll)
        m_listsScroll->ensureWidgetVisible(e->button);

    if (e->button)
        e->button->startInlineRename(e->name);
}

// Переключение на соседний список (Ctrl+Tab / Ctrl+Shift+Tab)
void MainWindow::switchListByDelta(int delta)
{
    if (m_lists.isEmpty())
        return;

    int index = -1;

    for (int i = 0; i < m_lists.size(); ++i)
    {
        if (m_lists.at(i).view == m_listStack->currentWidget())
        {
            index = i;
            break;
        }
    }

    if (index < 0)
        index = 0;

    const int count = m_lists.size();
    index = ((index + delta) % count + count) % count;

    ListEntry &entry = m_lists[index];

    switchToList(entry.view);
    setActiveButton(entry.button);

    if (m_listsScroll && entry.button)
        m_listsScroll->ensureWidgetVisible(entry.button);
}

void MainWindow::deleteList(ListDropButton *button)
{
    int idx = -1;
    for (int i = 0; i < m_lists.size(); ++i)
    {
        if (m_lists[i].button == button)
        {
            idx = i;
            break;
        }
    }
    if (idx < 0)
        return;

    if (!confirmDelete(
            "Удалить список",
            QString("Удалить список \"%1\" вместе со всем содержимым?")
                .arg(m_lists[idx].name)))
    {
        return;
    }
    beginUndoStep();

    ListDropButton *btn  = m_lists[idx].button;
    AnimeListView  *view = m_lists[idx].view;
    bool wasCurrent = (m_listStack->currentWidget() == view);

    // Если этот список сейчас синхронизируется — забываем про него,
    // иначе ответ от Shikimori придёт уже на удалённый виджет
    if (m_syncTargetList == view)
        m_syncTargetList = nullptr;

    m_listsLayout->removeWidget(btn);
    m_listStack->removeWidget(view);

    m_lists.removeAt(idx);

    // Скрываем и пересчитываем раскладку сразу: иначе на месте удалённого
    // списка до следующего события остаётся пустое место
    btn->hide();
    m_listsLayout->invalidate();
    m_listsLayout->activate();

    btn->deleteLater();
    view->deleteLater();

    if (wasCurrent)
    {
        if (!m_lists.isEmpty())
        {
            switchToList(m_lists[0].view);
            setActiveButton(m_lists[0].button);
        }
        else
        {
            m_pageTitle->clear();
        }
    }

    saveCollection();
}

// ============================================================
// Перестановка списков и дропы на них
// ============================================================

void MainWindow::handleListReorder(ListDropButton *source,
                                   ListDropButton *target)
{
    if (!source || !target || source == target)
        return;

    // ---------- Ищем ИСТОЧНИК и ЦЕЛЬ в оригинальном массиве ----------
    int srcIdx = -1;
    int tgtIdx = -1;

    for (int i = 0; i < m_lists.size(); ++i)
    {
        if (m_lists[i].button == source)
            srcIdx = i;
        if (m_lists[i].button == target)
            tgtIdx = i;
    }

    if (srcIdx < 0 || tgtIdx < 0)
        return;

    // ---------- Достаём источник ----------
    ListEntry entry = m_lists.takeAt(srcIdx);

    // ---------- Вставляем на ИСХОДНУЮ позицию цели ----------
    // Не пересчитываем tgtIdx — insert() сам корректно обработает,
    // что массив стал на 1 короче
    if (tgtIdx < 0)
        tgtIdx = 0;
    if (tgtIdx > m_lists.size())
        tgtIdx = m_lists.size();

    m_lists.insert(tgtIdx, entry);

    // Плавная перестановка: анимацию двигает наш таймер, поэтому она
    // учитывает частоту кадров из настроек
    const int targetIndex = tgtIdx;

    Anim::animateLayoutShift(m_listsContainer, [this, entry, targetIndex]() {
        m_listsLayout->removeWidget(entry.button);
        m_listsLayout->insertWidget(targetIndex, entry.button);
        entry.button->show();
    }, 180);

    saveCollection();
}

void MainWindow::handleDropOnList(ListDropButton *button,
                                  const QString &type,
                                  quintptr ptr)
{
    if (!button)
        return;

    ListEntry *targetEntry = findEntryByButton(button);
    if (!targetEntry)
        return;

    AnimeListView *targetView = targetEntry->view;
    if (!targetView)
        return;

    // Кладём в конец ПОСЛЕДНЕЙ категории списка — то есть в самый
    // конец списка, как и для пачки
    CategoryWidget *targetCat = nullptr;
    QList<CategoryWidget*> cats = targetView->categories();

    if (cats.isEmpty())
        targetCat = targetView->addCategory("Разное");
    else
        targetCat = cats.last();

    if (!targetCat)
        return;

    if (type == "card")
    {
        AnimeCardWidget *card = reinterpret_cast<AnimeCardWidget*>(ptr);
        if (!card)
            return;

        if (targetCat->cards().contains(card))
        {
            // Карточка уже в этой категории. Если она лежит в папке —
            // вынимаем её на верхний уровень, иначе drop игнорируем.
            for (FolderCardWidget *fld : targetCat->folders())
            {
                if (!fld->cards().contains(card))
                    continue;

                fld->removeCard(card);
                targetCat->addCard(card);
                saveCollection();
                updateAllCounters();
                return;
            }

            return;
        }

        // Ищем источник
        bool removed = false;

        for (const ListEntry &e : std::as_const(m_lists))
        {
            for (CategoryWidget *c : e.view->categories())
            {
                // Сначала проверяем прямые карточки
                for (AnimeCardWidget *existing : c->directCards())
                {
                    if (existing == card)
                    {
                        c->takeCard(card);
                        removed = true;
                        break;
                    }
                }
                if (removed)
                    break;

                for (FolderCardWidget *fld : c->folders())
                {
                    if (fld->cards().contains(card))
                    {
                        fld->removeCard(card);
                        removed = true;
                        break;
                    }
                }
                if (removed)
                    break;
            }
            if (removed)
                break;
        }

        targetCat->addCard(card);
        saveCollection();

        for (const ListEntry &e : std::as_const(m_lists))
            updateListCounter(e.view);
    }
    else if (type == "folder")
    {
        FolderCardWidget *folder = reinterpret_cast<FolderCardWidget*>(ptr);
        if (!folder)
            return;

        if (targetCat->folders().contains(folder))
            return;

        for (const ListEntry &e : std::as_const(m_lists))
        {
            for (CategoryWidget *c : e.view->categories())
            {
                if (c->folders().contains(folder))
                {
                    c->takeFolder(folder);
                    targetCat->addFolder(folder);
                    saveCollection();

                    for (const ListEntry &e2 : std::as_const(m_lists))
                        updateListCounter(e2.view);
                    return;
                }
            }
        }
    }

    // Снимаем подсветку со всех кнопок
    for (const ListEntry &e : std::as_const(m_lists))
        e.button->setActive(e.button == button);
}

// ============================================================
// Работа с аниме
// ============================================================

void MainWindow::addAnimeToView(AnimeListView *view,
                                CategoryWidget *presetCategory)
{
    if (!view)
        return;

    AddAnimeDialog dialog(this);

    connect(&dialog, &AddAnimeDialog::animeSelected, this,
            [this, view, presetCategory, &dialog](int id, const QString &name,
                         const QString &russianName,
                         int episodes, double score,
                         const QPixmap &poster,
                         const QString &posterUrl,
                         const QByteArray &posterData)
            {
                CategoryWidget *targetCat = nullptr;
                QList<CategoryWidget*> cats = view->categories();

                // Плюсик нажат в конкретной категории — добавляем сразу
                // туда, без лишнего вопроса
                if (presetCategory && cats.contains(presetCategory))
                {
                    targetCat = presetCategory;
                }
                else if (cats.isEmpty())
                {
                    targetCat = view->addCategory("Разное");
                }
                else if (cats.size() == 1)
                {
                    targetCat = cats.first();
                }
                else
                {
                    QStringList names;
                    for (CategoryWidget *c : std::as_const(cats))
                        names << c->name();

                    InputDialog dlg("Категория",
                                    "Куда добавить аниме?",
                                    names,
                                    this);

                    Anim::showDialog(&dlg); // <-- Вместо dlg.exec()

                    if (dlg.result() != QDialog::Accepted)
                        return;

                    targetCat = view->categoryByName(dlg.selectedItem());
                }

                if (!targetCat)
                    return;   // отменили выбор категории — поиск остаётся

                // Добавление — отдельный шаг отмены
                beginUndoStep();

                AnimeCardWidget *card = new AnimeCardWidget();

                // Уникальный id карточки — отмена и перенос различают
                // карточки по нему
                card->setUid(QUuid::createUuid().toString(
                    QUuid::WithoutBraces));

                QString posterPath;
                if (!poster.isNull() && id > 0)
                {
                    // Оригинал сохраняем как есть, в его формате
                    posterPath = CollectionStore::savePosterAndThumb(
                        posterData, poster.toImage(), id);
                }

                card->setData(id, poster, name, russianName,
                              episodes, 0, score, 0.0, posterPath);
                card->setProperty("posterUrl", posterUrl);

                targetCat->addCard(card);
                connectCardSignals(card);

                saveCollection();
                updateListCounter(view);

                // Карточка добавлена — вот теперь закрываем окно поиска
                dialog.accept();
            });

    Anim::showDialog(&dialog); // <-- Вместо dialog.exec()
}

void MainWindow::editCard(AnimeCardWidget *card)
{
    // Редактируем прямо в большой карточке — отдельное окно не нужно
    showCardDetails(card, true);
}

void MainWindow::deleteCard(AnimeCardWidget *card)
{
    if (!card)
        return;

    beginUndoStep();

    for (const ListEntry &e : std::as_const(m_lists))
    {
        for (CategoryWidget *cat : e.view->categories())
        {
            // ---------- Сначала проверяем папки ----------
            for (FolderCardWidget *fld : cat->folders())
            {
                if (fld->cards().contains(card))
                {
                    fld->removeCard(card);
                    card->deleteLater();

                    saveCollection();
                    updateListCounter(e.view);
                    return;
                }
            }

            // ---------- Потом прямые карточки ----------
            for (AnimeCardWidget *c : cat->directCards())
            {
                if (c == card)
                {
                    // removeCard() сначала проигрывает fade, а потом
                    // реально убирает карточку и сам эмитит changed() —
                    // сохранение и счётчик обновятся уже после удаления
                    cat->removeCard(card);
                    return;
                }
            }
        }
    }
}

void MainWindow::handleCreateFolder(AnimeCardWidget *target,
                                    AnimeCardWidget *dragged)
{
    if (!target || !dragged || target == dragged)
        return;

    // ---------- 1. Ищем, где лежат карточки ----------
    CategoryWidget   *targetCat    = nullptr;
    CategoryWidget   *sourceCat    = nullptr;
    FolderCardWidget *targetFolder = nullptr;
    FolderCardWidget *sourceFolder = nullptr;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        for (CategoryWidget *c : e.view->categories())
        {
            for (AnimeCardWidget *card : c->cards())
            {
                if (card == target)  targetCat = c;
                if (card == dragged) sourceCat = c;
            }

            for (FolderCardWidget *fld : c->folders())
            {
                for (AnimeCardWidget *card : fld->cards())
                {
                    if (card == target)  { targetFolder = fld; targetCat = c; }
                    if (card == dragged) { sourceFolder = fld; sourceCat = c; }
                }
            }
        }
    }

    // Целевая карточка должна быть прямо в категории
    if (!targetCat || targetFolder)
        return;

    // ---------- 2. Спрашиваем имя ----------
    QString folderName = getInputText(
        "Новая папка",
        "Название папки для этих двух аниме:"
        );
    if (folderName.isEmpty())
        return;
    folderName = folderName.trimmed();
    if (folderName.isEmpty())
        return;

    // ---------- 3. Создаём папку ----------
    FolderCardWidget *folder = new FolderCardWidget();
    folder->setName(folderName);
    connectFolderSignals(folder, targetCat);

    // ---------- 4. Вычисляем индекс ДО удаления ----------
    int targetIdx = targetCat->widgetIndex(target);
    if (targetIdx < 0)
        targetIdx = targetCat->bodyLayout()->count();

    // ---------- 5. Убираем обе карточки ----------
    if (sourceFolder)
    {
        sourceFolder->removeCard(dragged);
    }
    else if (sourceCat && sourceCat != targetCat)
    {
        sourceCat->takeCard(dragged);
    }
    else if (sourceCat == targetCat)
    {
        int draggedIdx = targetCat->widgetIndex(dragged);

        targetCat->takeCard(dragged);

        // Если dragged был левее target — цель сдвинулась влево
        if (draggedIdx >= 0 && draggedIdx < targetIdx)
            targetIdx--;
    }

    targetCat->takeCard(target);

    if (targetIdx < 0)
        targetIdx = 0;

    int totalCount = targetCat->bodyLayout()->count();
    if (targetIdx > totalCount)
        targetIdx = totalCount;

    // ---------- 6. Вставляем папку на место target ----------
    targetCat->insertFolderAt(folder, targetIdx);

    // ---------- 7. Кладём обе карточки в папку ----------
    folder->addCard(dragged);
    folder->addCard(target);

    // ---------- 8. Сохраняем ----------
    saveCollection();

    for (const ListEntry &e : std::as_const(m_lists))
        updateListCounter(e.view);
}

// ============================================================
// Поиск по текущему списку
// ============================================================

// После изменения содержимого папки пересчитываем поиск/фильтр:
// иначе папка остаётся видимой, хотя уже не подходит, и раскладка «едет»
void MainWindow::refreshSearchForWidget(QWidget *item)
{
    if (!item || m_loading || m_restoring)
        return;

    CategoryWidget *cat = qobject_cast<CategoryWidget*>(item);

    if (!cat)
        cat = qobject_cast<CategoryWidget*>(item->parentWidget());

    AnimeListView *view = qobject_cast<AnimeListView*>(
        cat ? cat->parentWidget() : nullptr);

    if (!view)
        view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    if (!view)
        return;

    const QString query = m_searchBox ? m_searchBox->text() : QString();

    if (query.trimmed().isEmpty() && filterFor(view).isEmpty())
        return;

    applySearch(query, view);

    // Папка после переноса карточки ещё доигрывает свою анимацию и может
    // снова показаться — пересчитываем ещё раз, когда всё уляжется
    QPointer<AnimeListView> safeView(view);

    QTimer::singleShot(90, this, [this, query, safeView]() {
        if (!safeView || !m_searchBox)
            return;

        const QString current = m_searchBox->text();

        if (current.trimmed().isEmpty() && filterFor(safeView).isEmpty())
            return;

        applySearch(current, safeView);
    });
}

void MainWindow::applySearch(const QString &query, AnimeListView *view)
{
    if (!view)
        view = qobject_cast<AnimeListView*>(m_listStack->currentWidget());

    if (!view)
        return;

    QString q = query.trimmed().toLower();

    const FilterState filter = filterFor(view);
    const bool filterActive = !filter.isEmpty();

    auto matchesName = [&q](AnimeCardWidget *card) {
        if (q.isEmpty())
            return true;

        return card->originalName().toLower().contains(q)
               || card->russianName().toLower().contains(q);
    };

    auto matchesFilter = [this, &filter](AnimeCardWidget *card) {
        if (filter.isEmpty())
            return true;

        return filter.matches(cardFilterValues(card));
    };

    for (CategoryWidget *cat : view->categories())
    {
        bool categoryHasVisible = false;

        // ---------- Прямые карточки ----------
        for (AnimeCardWidget *card : cat->directCards())
        {
            const bool visible = matchesName(card) && matchesFilter(card);

            card->setVisible(visible);

            if (visible)
                categoryHasVisible = true;
        }

        // ---------- Папки ----------
        for (FolderCardWidget *folder : cat->folders())
        {
            // Имя папки учитываем только при поиске, не при фильтре
            const bool folderNameMatches =
                !q.isEmpty() && folder->name().toLower().contains(q);

            const bool searchActive = !q.isEmpty() || filterActive;

            // Есть ли в папке хоть одна подходящая карточка
            bool anyInnerVisible = false;

            for (AnimeCardWidget *inner : folder->cards())
            {
                if ((folderNameMatches || matchesName(inner))
                    && matchesFilter(inner))
                {
                    anyInnerVisible = true;
                    break;
                }
            }

            const bool folderHasMatch = folderNameMatches || anyInnerVisible;

            // Папка видна, если фильтра нет, совпало её имя или что-то внутри
            const bool folderVisible = !searchActive || folderHasMatch;

            for (AnimeCardWidget *inner : folder->cards())
            {
                const bool innerMatches =
                    (folderNameMatches || matchesName(inner))
                    && matchesFilter(inner);

                inner->setSearchMatch(searchActive && innerMatches);

                if (!folder->waveActive())
                {
                    // Если папка открыта и в ней есть совпадения — показываем
                    // все карточки; иначе только подходящие. И главное:
                    // если папка скрыта — прячем и её карточки, иначе они
                    // остаются висеть на фоне
                    const bool showAll =
                        folder->isOpen() && searchActive && folderHasMatch;

                    inner->setVisible(folderVisible
                                      && (showAll
                                          || (folder->isOpen() && innerMatches)));
                }
            }

            // Папка, которую скрыл поиск, закрывается: иначе её карточки
            // остаются висеть на фоне (папка открыта и показывает их сама)
            if (!folderVisible && folder->isOpen())
                folder->setOpen(false, true);

            folder->setVisible(folderVisible);

            if (folderVisible)
                categoryHasVisible = true;
        }

        // При активном фильтре пустые категории не показываем
        cat->setVisible(!filterActive || categoryHasVisible);

        cat->relayout();
    }

    // Папка закрылась и убрала карточки из раскладки не мгновенно —
    // пересобираем ещё раз, иначе на месте папки остаётся пустота
    QPointer<AnimeListView> safeView(view);

    QTimer::singleShot(260, this, [safeView]() {
        if (!safeView)
            return;

        for (CategoryWidget *cat : safeView->categories())
            cat->relayout();
    });
}
// ============================================================
// Нижняя панель кнопок: сворачивание
// ============================================================

void MainWindow::positionBottomToggle()
{
    if (!m_bottomToggleButton || !m_rightPanel || !m_listStack)
        return;

    // Список заканчивается кнопкой «+ Добавить категорию» высотой 40 px.
    // Треугольник ставим в левое поле панели чуть выше неё.
    const QPoint stackBottom =
        m_listStack->mapTo(m_rightPanel,
                           QPoint(0, m_listStack->height()));

    const int addCategoryHeight = 40;
    const int toggleWidth       = m_bottomToggleButton->width();
    const int toggleHeight      = m_bottomToggleButton->height();

    const int x = qMax(2, 30 - toggleWidth - 4);

    // Насколько панель сейчас раскрыта (0 — свёрнута, 1 — развёрнута).
    // Считаем по текущей высоте панели, чтобы во время анимации
    // треугольник ехал вместе с ней, а не прыгал в конечную точку
    qreal progress = 1.0;

    if (m_bottomBar && m_bottomBar->isVisible() && m_bottomBarFullHeight > 0)
    {
        progress = qBound(qreal(0.0),
                          qreal(m_bottomBar->height()) / m_bottomBarFullHeight,
                          qreal(1.0));
    }
    else if (m_bottomCollapsed)
    {
        progress = 0.0;
    }

    // Развёрнуто — треугольник над кнопкой «Добавить категорию»,
    // свёрнуто — у самого низа списка (кнопка тоже скрыта)
    int y = stackBottom.y() - (toggleHeight + 6)
            - qRound(addCategoryHeight * progress);

    if (y < 0)
        y = 0;

    m_bottomToggleButton->move(x, y);
    m_bottomToggleButton->show();
    m_bottomToggleButton->raise();
}

void MainWindow::setBottomPanelCollapsed(bool collapsed, bool persist)
{
    m_bottomCollapsed = collapsed;

    if (m_bottomToggleButton)
    {
        m_bottomToggleButton->setText(collapsed ? QStringLiteral("▸")
                                                : QStringLiteral("▾"));

        m_bottomToggleButton->setToolTip(collapsed
                                             ? "Показать панель кнопок"
                                             : "Скрыть панель кнопок");
    }

    // Кнопка «+ Добавить категорию» живёт внутри каждого списка —
    // её тоже прячем, чтобы внизу ничего не оставалось
    for (const ListEntry &e : std::as_const(m_lists))
        e.view->setChromeVisible(!collapsed);

    if (persist)
    {
        QSettings settings;
        settings.setValue("settings/bottomPanelCollapsed", collapsed);
    }

    const int duration = 200;
    const bool animate = Anim::enabled() && isVisible() && m_bottomBar && m_bottomAnim;

    auto setChildrenVisible = [this](bool visible) {
        if (m_mergeFoldersButton)
            m_mergeFoldersButton->setVisible(visible);

        if (m_syncListButton)
            m_syncListButton->setVisible(visible);

        if (m_addAnimeButton)
            m_addAnimeButton->setVisible(visible);
    };

    if (!animate)
    {
        setChildrenVisible(!collapsed);

        if (m_bottomBar)
        {
            m_bottomBar->setMinimumHeight(0);
            m_bottomBar->setMaximumHeight(QWIDGETSIZE_MAX);
            m_bottomBar->setVisible(!collapsed);
        }

        QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
        return;
    }

    if (collapsed)
    {
        const int fullHeight = m_bottomBar->height();

        if (fullHeight > 4)
            m_bottomBarFullHeight = fullHeight;

        m_bottomAnim->start(fullHeight, 0, duration, [this, setChildrenVisible]() {
            if (!m_bottomCollapsed)
                return;

            // Панель не скрываем: оставляем её нулевой высоты, иначе
            // layout убирает отступ между виджетами и треугольник
            // дёргается на несколько пикселей
            setChildrenVisible(false);
            m_bottomBar->setMinimumHeight(0);
            m_bottomBar->setMaximumHeight(0);

            QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
        });
    }
    else
    {
        setChildrenVisible(true);
        m_bottomBar->setVisible(true);
        m_bottomBar->setMinimumHeight(0);
        m_bottomBar->setMaximumHeight(0);

        const int fullHeight = qMax(m_bottomBar->sizeHint().height(),
                                    m_bottomBarFullHeight);

        m_bottomAnim->start(0, fullHeight, duration, [this]() {
            if (m_bottomCollapsed)
                return;

            m_bottomBar->setMinimumHeight(0);
            m_bottomBar->setMaximumHeight(QWIDGETSIZE_MAX);
        });
    }

    QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
}

// Подписи списков замораживаем отдельно: пока панель едет, ширину
// кнопок пересчитывать нельзя, иначе счётчик прыгает на новую строку
void MainWindow::freezeListLabels(bool frozen)
{
    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (!e.button)
            continue;

        e.button->setLayoutFrozen(frozen);

        if (!frozen)
            e.button->refreshLabelLayout();
    }
}

void MainWindow::freezeCardLayouts(bool frozen)
{
    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (!e.view)
            continue;

        for (CategoryWidget *cat : e.view->categories())
        {
            if (!cat || !cat->bodyLayout())
                continue;

            QWidget *body = cat->bodyLayout()->parentWidget();

            if (!body || !body->layout())
                continue;

            body->layout()->setEnabled(!frozen);
        }
    }
}

void MainWindow::animateCardLayouts()
{
    for (const ListEntry &e : std::as_const(m_lists))
    {
        if (!e.view)
            continue;

        for (CategoryWidget *cat : e.view->categories())
        {
            if (!cat || !cat->bodyLayout())
                continue;

            QWidget *body = cat->bodyLayout()->parentWidget();

            if (!body || !body->layout())
                continue;

            body->layout()->setEnabled(true);

            // Плавно разводим карточки по новым местам
            Anim::animateLayoutShift(body, [body]() {
                body->layout()->invalidate();
                body->layout()->activate();
            }, 180);
        }
    }
}

void MainWindow::setFullScreenMode(bool on)
{
    if (on == isFullScreen())
        return;

    if (on)
    {
        // Запоминаем, каким окно было: развёрнутым или обычным, и его размеры
        m_wasMaximizedBeforeFullscreen = isMaximized();
        m_geometryBeforeFullscreen = isMaximized() ? normalGeometry() : geometry();

        showFullScreen();
    }
    else
    {
        // Возвращаемся ровно в то состояние, что было до полного экрана
        if (m_wasMaximizedBeforeFullscreen)
        {
            showNormal();
            showMaximized();
        }
        else
        {
            showNormal();

            if (m_geometryBeforeFullscreen.isValid()
                && m_geometryBeforeFullscreen.width() > 200
                && m_geometryBeforeFullscreen.height() > 200)
            {
                setGeometry(m_geometryBeforeFullscreen);
            }
        }
    }

    QSettings settings;
    settings.setValue("settings/fullscreen", on);

    updateFullscreenButtons();

    // Раскладка сдвинулась — треугольники переставляем заново
    QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
    QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });
    QTimer::singleShot(0, this, [this]() { positionFullscreenButtons(); });
}

// Состояние окна поменялось (развернули, свернули, во весь экран) —
// кнопки окна показываем/прячем и переставляем
void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);

    if (event->type() == QEvent::WindowStateChange)
    {
#ifdef Q_OS_WIN
        applyCaptionColor(this);
#endif
        updateFullscreenButtons();

        QTimer::singleShot(0, this, [this]() { positionFullscreenButtons(); });
        QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });
        QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
    }
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);

#ifdef Q_OS_WIN
    applyCaptionColor(this);
#endif

    // Окно могло открыться сразу во весь экран (из настроек) —
    // кнопки окна нужно показать и поставить на место
    updateFullscreenButtons();

    QTimer::singleShot(0, this, [this]() { positionFullscreenButtons(); });
    QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });
    QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
}

// Esc выходит из полноэкранного режима
void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && isFullScreen())
    {
        setFullScreenMode(false);
        event->accept();
        return;
    }

    QMainWindow::keyPressEvent(event);
}

void MainWindow::updateFullscreenButtons()
{
    if (!m_fullscreenButtons)
        return;

    m_fullscreenButtons->setVisible(isFullScreen());

    if (isFullScreen())
        positionFullscreenButtons();
}

void MainWindow::positionFullscreenButtons()
{
    if (!m_fullscreenButtons || !m_rightPanel)
        return;

    m_fullscreenButtons->adjustSize();

    const int w = m_fullscreenButtons->sizeHint().width();
    const int h = m_fullscreenButtons->sizeHint().height();

    // Прижимаем к самому углу окна
    const int x = qMax(0, m_rightPanel->width() - w - 4);
    const int y = 4;

    m_fullscreenButtons->setGeometry(x, y, w, h);
    m_fullscreenButtons->raise();
}

void MainWindow::positionLeftToggle()
{
    if (!m_leftToggleButton || !m_rightPanel)
        return;

    const int h = m_leftToggleButton->height();

    int y = 22;

    if (m_pageTitle)
        y = m_pageTitle->y() + (m_pageTitle->height() - h) / 2;

    m_leftToggleButton->move(4, qMax(2, y));
    m_leftToggleButton->raise();
}

void MainWindow::setLeftPanelCollapsed(bool collapsed, bool persist)
{
    m_leftCollapsed = collapsed;

    if (m_leftToggleButton)
    {
        m_leftToggleButton->setText(collapsed ? QStringLiteral("▸")
                                              : QStringLiteral("◂"));
        m_leftToggleButton->setToolTip(
            collapsed ? QStringLiteral("Показать панель со списками")
                      : QStringLiteral("Скрыть панель со списками"));
    }

    if (persist)
    {
        QSettings settings;
        settings.setValue("settings/leftPanelCollapsed", collapsed);
    }

    if (!m_leftPanel)
        return;

    constexpr int fullWidth = 260;
    const int duration = 200;

    if (!Anim::enabled() || !isVisible() || !m_leftAnim)
    {
        m_leftPanel->setVisible(!collapsed);
        m_leftPanel->setFixedWidth(fullWidth);
        QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });
        return;
    }

    // Пока панель едет — не пересчитываем ни подписи списков, ни сетку
    freezeListLabels(true);
    freezeCardLayouts(true);

    if (collapsed)
    {
        m_leftAnim->start(m_leftPanel->width(), 0, duration, [this]() {
            if (!m_leftCollapsed)
                return;

            m_leftPanel->setVisible(false);
            m_leftPanel->setFixedWidth(260);

            // Подписи оставляем замороженными (панель всё равно скрыта),
            // а карточки плавно разводим по новым местам
            freezeCardLayouts(false);
            animateCardLayouts();

            QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });
        });
    }
    else
    {
        m_leftPanel->setFixedWidth(0);
        m_leftPanel->setVisible(true);

        m_leftAnim->start(0, fullWidth, duration, [this]() {
            if (m_leftCollapsed)
                return;

            m_leftPanel->setFixedWidth(260);

            // Панель раскрыта — пересчитываем подписи и разводим карточки
            freezeListLabels(false);
            freezeCardLayouts(false);
            animateCardLayouts();
        });
    }
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);

    QTimer::singleShot(0, this, [this]() { positionBottomToggle(); });
    QTimer::singleShot(0, this, [this]() { positionLeftToggle(); });
}

// ============================================================
// Кнопки списков
// ============================================================

void MainWindow::setActiveButton(ListDropButton *button)
{
    for (const ListEntry &e : std::as_const(m_lists))
        applyButtonStyle(e.button, e.button == button);
}



// ============================================================
// Источник статистики: приложение или профиль Shikimori
// ============================================================

void MainWindow::setStatsSource(bool fromShikimori)
{
    m_statsFromShikimori = fromShikimori;

    QSettings settings;
    settings.setValue("statistics/fromShikimori", fromShikimori);

    auto applyStyle = [](QPushButton *button, bool active) {
        if (!button)
            return;

        if (active)
        {
            button->setStyleSheet(
                QString("QPushButton {"
                        "    color: white;"
                        "    background-color: %1;"
                        "    border: 1px solid %2;"
                        "    border-radius: 6px;"
                        "    padding: 4px 10px;"
                        "    font-size: %3px;"
                        "}")
                    .arg(Theme::Color::AccentBlue(),
                         Theme::Color::AccentBlueHover(),
                         QString::number(Theme::Size::FontS)));
        }
        else
        {
            button->setStyleSheet(
                QString("QPushButton {"
                        "    color: %1;"
                        "    background-color: transparent;"
                        "    border: 1px solid %2;"
                        "    border-radius: 6px;"
                        "    padding: 4px 10px;"
                        "    font-size: %3px;"
                        "}")
                    .arg(Theme::Color::TextSecondary(),
                         Theme::Color::Border(),
                         QString::number(Theme::Size::FontS)));
        }
    };

    applyStyle(m_statsLocalButton, !fromShikimori);
    applyStyle(m_statsShikiButton, fromShikimori);

    if (m_statsPage && m_statsPage->isVisible())
        refreshStatistics();
}

void MainWindow::setStatsLoading(bool loading)
{
    if (!m_statsSpinner)
        return;

    if (loading)
        m_statsSpinner->start();
    else
        m_statsSpinner->stop();
}

void MainWindow::requestStatsFromShikimori()
{
    if (!m_auth || !m_auth->isAuthenticated())
        return;

    m_statsOnlyFetch = true;

    setStatsLoading(true);

    // Страховка: если ответ не придёт вообще, кольцо не должно крутиться вечно
    QTimer::singleShot(20000, this, [this]() {
        if (!m_statsOnlyFetch)
            return;

        m_statsOnlyFetch = false;
        setSyncBusy(false);
        setStatsLoading(false);
    });

    m_auth->fetchStatsRates();
}

// Пересчёт статистики по данным профиля Shikimori
void MainWindow::refreshStatsFromRates()
{
    if (!m_statsPage)
        return;

    QLabel *bigNumber = m_statsPage->findChild<QLabel*>("StatisticsBigNumber");
    QLabel *statuses = m_statsPage->findChild<QLabel*>("StatisticsStatuses");

    int completed = 0;
    int total = m_statsRates.size();

    QHash<QString, int> statusNames;
    QHash<QString, int> kinds;
    QHash<QString, int> genres;
    QHash<QString, int> themes;
    QHash<QString, int> studios;
    QHash<QString, int> years;

    for (auto it = m_statsRates.constBegin(); it != m_statsRates.constEnd(); ++it)
    {
        const ShikimoriRate &rate = it.value();

        if (rate.status == QLatin1String("completed"))
            ++completed;

        const QString listName = ShikimoriRates::listNameForStatus(rate.status);
        statusNames[listName.isEmpty() ? rate.status : listName] += 1;

        // Жанры, типы, студии и годы — из локального кэша данных
        const ShikimoriAnimeInfo info = m_animeInfo.value(it.key());

        auto addCount = [](QHash<QString, int> &hash, const QString &key) {
            if (!key.isEmpty())
                hash[key] += 1;
        };

        addCount(kinds, ShikimoriInfo::kindLabel(info.kind));

        for (const QString &g : info.genres)
            addCount(genres, g);

        for (const QString &theme : info.themes)
            addCount(themes, theme);

        for (const QString &studio : info.studios)
            addCount(studios, studio);

        if (!info.airedOn.isEmpty())
            addCount(years, info.airedOn.left(4));
    }

    if (bigNumber)
        bigNumber->setText(QString::number(completed));

    auto fillLabel = [this](const QString &objectName,
                            const QHash<QString, int> &hash) {
        QLabel *label = m_statsPage->findChild<QLabel*>(objectName);

        if (!label)
            return;

        QList<QPair<int, QString>> sorted;

        for (auto it = hash.constBegin(); it != hash.constEnd(); ++it)
            sorted.append({ it.value(), it.key() });

        std::sort(sorted.begin(), sorted.end(),
                  [](const QPair<int, QString> &a, const QPair<int, QString> &b) {
            if (a.first != b.first)
                return a.first > b.first;

            return a.second < b.second;
        });

        if (sorted.isEmpty())
        {
            label->setText("—");
            return;
        }

        QStringList lines;

        for (const auto &pair : sorted)
            lines << QStringLiteral("%1 — <b>%2</b>").arg(pair.second).arg(pair.first);

        label->setText(lines.join("<br>"));
    };

    if (statuses)
    {
        QStringList lines;

        for (auto it = statusNames.constBegin(); it != statusNames.constEnd(); ++it)
            lines << QStringLiteral("%1 — <b>%2</b>").arg(it.key()).arg(it.value());

        statuses->setText(lines.isEmpty() ? QStringLiteral("—") : lines.join("<br>"));
    }

    if (QLabel *caption = m_statsPage->findChild<QLabel*>("StatisticsSource"))
    {
        caption->setText(QString("Коллекция приложения — %1 аниме в списках")
                             .arg(total));
    }

    fillLabel("StatisticsKinds", kinds);
    fillLabel("StatisticsGenres", genres);
    fillLabel("StatisticsThemes", themes);
    fillLabel("StatisticsStudios", studios);
    fillLabel("StatisticsYears", years);

    if (QLabel *caption = m_statsPage->findChild<QLabel*>("StatisticsSource"))
        caption->setText("Профиль Shikimori");

    Q_UNUSED(total);
}

// ============================================================
// Статистика коллекции
// ============================================================

void MainWindow::showStatistics()
{
    if (!m_statsPage || !m_listStack)
        return;

    const bool showStats = m_listStack->isVisible();

    m_listStack->setVisible(!showStats);
    m_statsPage->setVisible(showStats);

    if (showStats)
    {
        refreshStatistics();
        m_pageTitle->setText("Статистика");
    }
    else
    {
        ListEntry *e = findEntryByView(
            qobject_cast<AnimeListView*>(m_listStack->currentWidget()));

        if (e)
            m_pageTitle->setText(e->name);
    }
}

QWidget *MainWindow::buildStatisticsPage()
{
    auto *page = new QWidget(this);
    page->setObjectName("StatisticsPage");
    page->setStyleSheet(
        QString("#StatisticsPage { background-color: %1; }")
            .arg(Theme::Color::Background()));

    QVBoxLayout *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    QScrollArea *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(
        QString("QScrollArea { background-color: %1; border: none; }"
                "QScrollArea > QWidget > QWidget { background-color: %1; }")
            .arg(Theme::Color::Background()));

    QWidget *content = new QWidget(scroll);
    content->setObjectName("StatisticsContent");
    content->setStyleSheet(
        QString("#StatisticsContent { background-color: %1; }")
            .arg(Theme::Color::Background()));

    QVBoxLayout *layout = new QVBoxLayout(content);
    layout->setContentsMargins(28, 24, 28, 32);
    layout->setSpacing(18);
    layout->setAlignment(Qt::AlignTop);

    // ---------- Кнопка обновления ----------
    auto *refreshRow = new QHBoxLayout();
    refreshRow->setContentsMargins(0, 0, 0, 0);
    refreshRow->setSpacing(6);

    // Переключатель источника статистики
    auto *sourceLabel = new QLabel("Источник:", content);
    sourceLabel->setStyleSheet(
        QString("QLabel { color: %1; font-size: %2px; }")
            .arg(Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontS)));

    m_statsLocalButton = new QPushButton("Приложение", content);
    m_statsShikiButton = new QPushButton("Shikimori", content);

    for (QPushButton *button : { m_statsLocalButton, m_statsShikiButton })
    {
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedHeight(28);
    }

    connect(m_statsLocalButton, &QPushButton::clicked, this,
            [this]() { setStatsSource(false); });

    connect(m_statsShikiButton, &QPushButton::clicked, this,
            [this]() { setStatsSource(true); });

    refreshRow->addWidget(sourceLabel);
    refreshRow->addWidget(m_statsLocalButton);
    refreshRow->addWidget(m_statsShikiButton);

    auto *refreshButton = new QToolButton(content);
    refreshButton->setText("⟳");
    refreshButton->setToolTip("Обновить статистику, имя и аватар");
    refreshButton->setCursor(Qt::PointingHandCursor);
    refreshButton->setFocusPolicy(Qt::NoFocus);
    refreshButton->setFixedSize(32, 32);
    refreshButton->setStyleSheet(
        QString("QToolButton {"
                "    color: %1;"
                "    background-color: %2;"
                "    border: 1px solid %3;"
                "    border-radius: 16px;"
                "    font-size: 17px;"
                "}"
                "QToolButton:hover { background-color: %4; }")
            .arg(Theme::Color::TextSecondary(),
                 Theme::Color::Surface(),
                 Theme::Color::Border(),
                 Theme::Color::SurfaceHover()));

    connect(refreshButton, &QToolButton::clicked, this, [this]() {
        if (m_auth && m_auth->isAuthenticated())
        {
            // Переспросим имя/аватар и пересчитаем
            m_auth->refreshUserInfo();
        }

        // Статистика из Shikimori — заново запросим данные профиля
        if (m_statsFromShikimori)
            requestStatsFromShikimori();

        if (QWidget *page = m_statsPage)
        {
            if (QLabel *avatarLabel = page->findChild<QLabel*>("StatisticsAvatar"))
                avatarLabel->setPixmap(QPixmap());
        }

        refreshStatistics();
    });

    // Кнопка + кольцо загрузки поверх неё
    auto *refreshWrap = new QWidget(content);
    refreshWrap->setFixedSize(40, 40);

    auto *refreshWrapLayout = new QGridLayout(refreshWrap);
    refreshWrapLayout->setContentsMargins(4, 4, 4, 4);
    refreshWrapLayout->addWidget(refreshButton, 0, 0);

    m_statsSpinner = new StatsSpinner(refreshWrap);
    m_statsSpinner->setGeometry(0, 0, 40, 40);
    m_statsSpinner->hide();

    refreshRow->addWidget(refreshWrap);
    refreshRow->addStretch();   // кнопка прижата к левому краю
    layout->addLayout(refreshRow);

    // ---------- Профиль и большая цифра (по центру) ----------
    auto *avatar = new QLabel(content);
    avatar->setObjectName("StatisticsAvatar");
    avatar->setFixedSize(144, 144);
    avatar->setAlignment(Qt::AlignCenter);
    avatar->setStyleSheet(
        QString("QLabel {"
                "    background-color: %1;"
                "    border: 2px solid %2;"
                "    border-radius: 72px;"
                "    color: %3;"
                "    font-size: %4px;"
                "}")
            .arg(Theme::Color::Surface(),
                 Theme::Color::Border(),
                 Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontS)));

    layout->addWidget(avatar, 0, Qt::AlignHCenter | Qt::AlignTop);

    auto *nameLabel = new QLabel(content);
    nameLabel->setObjectName("StatisticsUserName");
    nameLabel->setAlignment(Qt::AlignCenter);
    nameLabel->setStyleSheet(
        QString("QLabel { color: %1; font-size: %2px; font-weight: bold; }")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontXL)));

    layout->addWidget(nameLabel, 0, Qt::AlignHCenter);

    auto *source = new QLabel(content);
    source->setObjectName("StatisticsSource");
    source->setAlignment(Qt::AlignCenter);
    source->setStyleSheet(
        QString("QLabel { color: %1; font-size: %2px; }")
            .arg(Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontS)));
    layout->addWidget(source, 0, Qt::AlignHCenter);

    auto *statusLabel = new QLabel(content);
    statusLabel->setObjectName("StatisticsAuthStatus");
    statusLabel->setAlignment(Qt::AlignCenter);
    statusLabel->setStyleSheet(
        QString("QLabel { color: %1; font-size: %2px; }")
            .arg(Theme::Color::TextMuted(),
                 QString::number(Theme::Size::FontS)));

    layout->addWidget(statusLabel, 0, Qt::AlignHCenter);

    auto *bigNumber = new QLabel(content);
    bigNumber->setObjectName("StatisticsBigNumber");
    bigNumber->setAlignment(Qt::AlignCenter);
    bigNumber->setStyleSheet(
        QString("QLabel { color: %1; font-size: 64px; font-weight: bold; }")
            .arg(Theme::Color::AccentBlue()));

    auto *bigCaption = new QLabel("аниме просмотрено", content);
    bigCaption->setAlignment(Qt::AlignCenter);
    bigCaption->setStyleSheet(
        QString("QLabel { color: %1; font-size: %2px; }")
            .arg(Theme::Color::TextSecondary(),
                 QString::number(Theme::Size::FontL)));

    layout->addSpacing(4);
    layout->addWidget(bigNumber, 0, Qt::AlignHCenter);
    layout->addWidget(bigCaption, 0, Qt::AlignHCenter);


    // ---------- Блоки разбивки: три столбца ----------
    QGridLayout *grid = new QGridLayout();
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(14);

    auto makeSection = [content, grid](int column, int row,
                                       const QString &title,
                                       const QString &objectName) {
        auto *box = new QWidget(content);
        box->setStyleSheet("background: transparent;");

        auto *boxLayout = new QVBoxLayout(box);
        boxLayout->setContentsMargins(0, 0, 0, 0);
        boxLayout->setSpacing(6);

        auto *header = new QLabel(title, box);
        header->setStyleSheet(
            QString("QLabel { color: %1; font-size: %2px; font-weight: bold; }")
                .arg(Theme::Color::TextPrimary(),
                     QString::number(Theme::Size::FontXL)));

        auto *body = new QLabel(box);
        body->setObjectName(objectName);
        body->setWordWrap(true);
        body->setTextFormat(Qt::RichText);
        body->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        body->setStyleSheet(
            QString("QLabel { color: %1; font-size: %2px; line-height: 155%; }")
                .arg(Theme::Color::TextSecondary(),
                     QString::number(Theme::Size::FontL + 1)));

        boxLayout->addWidget(header);
        boxLayout->addWidget(body);

        grid->addWidget(box, row, column, Qt::AlignTop);

        return body;
    };

    // Первый ряд: типы, статусы, жанры, темы — по столбцу
    makeSection(0, 0, "По типам", "StatisticsKinds");
    makeSection(1, 0, "По статусам просмотра", "StatisticsStatuses");
    makeSection(2, 0, "По жанрам", "StatisticsGenres");
    makeSection(3, 0, "По темам", "StatisticsThemes");

    // Второй ряд: годы и студии
    makeSection(0, 1, "По годам выхода", "StatisticsYears");
    makeSection(1, 1, "По студиям", "StatisticsStudios");

    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(2, 1);
    grid->setColumnStretch(3, 1);

    layout->addLayout(grid);

    layout->addStretch();

    scroll->setWidget(content);
    outer->addWidget(scroll);

    return page;
}


// Аватар профиля: кэш на диске + загрузка с Shikimori.
// Вызывается независимо от того, какой источник статистики выбран.
void MainWindow::updateStatsAvatar()
{
    if (!m_statsPage)
        return;

    QLabel *avatar = m_statsPage->findChild<QLabel*>("StatisticsAvatar");

    if (!avatar)
        return;

    const bool authed = m_auth && m_auth->isAuthenticated();

    // Аватар: сначала локальный кэш (мгновенно), иначе качаем
    // и сохраняем — в следующий раз покажется сразу
    const QString currentAvatar = m_auth ? m_auth->avatarUrl() : QString();

    if (authed && m_network && !currentAvatar.isEmpty())
    {
        QDir cacheDir(QDir(dataDir()).filePath("avatars"));

        if (!cacheDir.exists())
            cacheDir.mkpath(".");

        const QString cachePath = cacheDir.filePath(
            QString::fromLatin1(QCryptographicHash::hash(
                currentAvatar.toUtf8(), QCryptographicHash::Sha1).toHex())
            + QStringLiteral(".png"));

        auto applyAvatar = [avatar](const QPixmap &source) {
            if (!avatar || source.isNull())
                return;

            QPixmap scaled = source.scaled(144, 144,
                                           Qt::KeepAspectRatioByExpanding,
                                           Qt::SmoothTransformation);

            QPixmap rounded(144, 144);
            rounded.fill(Qt::transparent);

            QPainter painter(&rounded);
            painter.setRenderHint(QPainter::Antialiasing, true);
            QPainterPath roundPath;
            roundPath.addEllipse(0, 0, 144, 144);
            painter.setClipPath(roundPath);
            painter.drawPixmap(0, 0, scaled);
            painter.end();

            avatar->setPixmap(rounded);
        };

        const bool sameUrl =
            avatar->property("loadedAvatar").toString() == currentAvatar;

        if (!sameUrl || avatar->pixmap().isNull())
        {
            QPixmap cached;

            if (cached.load(cachePath))
            {
                applyAvatar(cached);
                avatar->setProperty("loadedAvatar", currentAvatar);
            }
            else
            {
                QNetworkRequest request((QUrl(currentAvatar)));
                request.setHeader(QNetworkRequest::UserAgentHeader,
                                  QStringLiteral("anilection/1.0"));
                request.setTransferTimeout(8000);

                QNetworkReply *reply = m_network->get(request);

                connect(reply, &QNetworkReply::finished, this,
                        [avatar, reply, cachePath, currentAvatar, applyAvatar]() {
                    reply->deleteLater();

                    if (reply->error() != QNetworkReply::NoError)
                    {
                        // Дадим шанс перезагрузить позже
                        if (avatar)
                            avatar->setProperty("loadedAvatar", QString());

                        return;
                    }

                    QPixmap pixmap;
                    pixmap.loadFromData(reply->readAll());

                    if (pixmap.isNull())
                    {
                        if (avatar)
                            avatar->setProperty("loadedAvatar", QString());

                        return;
                    }

                    pixmap.save(cachePath, "PNG");
                    applyAvatar(pixmap);

                    if (avatar)
                        avatar->setProperty("loadedAvatar", currentAvatar);
                });
            }
        }
    }
}

void MainWindow::refreshStatistics()
{
    if (!m_statsPage)
        return;

    // Аватар грузим всегда — в обоих режимах
    updateStatsAvatar();

    // Статистика из профиля Shikimori
    if (m_statsFromShikimori)
    {
        if (QLabel *name = m_statsPage->findChild<QLabel*>("StatisticsUserName"))
            name->setText(m_auth && !m_auth->userName().isEmpty()
                              ? m_auth->userName() : QStringLiteral("Гость"));

        if (m_statsRatesReady)
        {
            refreshStatsFromRates();
            return;
        }

        // Данных ещё нет — показываем заглушки, а не цифры коллекции
        if (QLabel *big = m_statsPage->findChild<QLabel*>("StatisticsBigNumber"))
            big->setText("…");

        if (QLabel *source = m_statsPage->findChild<QLabel*>("StatisticsSource"))
            source->setText("Загрузка статистики из профиля Shikimori…");

        requestStatsFromShikimori();
        return;
    }

    if (QLabel *source = m_statsPage->findChild<QLabel*>("StatisticsSource"))
        source->setText("Статистика по коллекции приложения");

    QLabel *avatar = m_statsPage->findChild<QLabel*>("StatisticsAvatar");
    QLabel *name = m_statsPage->findChild<QLabel*>("StatisticsUserName");
    QLabel *bigNumber = m_statsPage->findChild<QLabel*>("StatisticsBigNumber");

    // ---------- Профиль ----------
    const bool authed = m_auth && m_auth->isAuthenticated();

    QLabel *status = m_statsPage->findChild<QLabel*>("StatisticsAuthStatus");

    if (name)
        name->setText(authed && !m_auth->userName().isEmpty()
                          ? m_auth->userName()
                          : QStringLiteral("Гость"));

    if (status)
    {
        if (!authed)
        {
            status->setText("Профиль Shikimori не подключён — "
                            "войдите, чтобы видеть ник и аватар");
        }
        else if (m_auth->userName().isEmpty())
        {
            status->setText("Профиль загружается… (нажмите ⟳, чтобы обновить)");
        }
        else
        {
            status->setText("Shikimori");
        }
    }

    if (avatar)
    {
        avatar->setText(authed ? QString() : QStringLiteral("нет входа"));

    // ---------- Общее количество просмотренного ----------
    int completed = 0;
    int total = 0;

    QHash<QString, int> kinds;
    QHash<QString, int> genres;
    QHash<QString, int> themes;
    QHash<QString, int> studios;
    QHash<QString, int> years;

    auto addCount = [](QHash<QString, int> &hash, const QString &key) {
        if (!key.isEmpty())
            hash[key] += 1;
    };

    QSet<int> countedIds;
    QSet<AnimeCardWidget*> countedCards;

    for (const ListEntry &e : std::as_const(m_lists))
    {
        const bool isCompletedList =
            e.name.compare(QStringLiteral("Просмотрено"), Qt::CaseInsensitive) == 0;

        QList<AnimeCardWidget*> cards;

        for (CategoryWidget *cat : e.view->categories())
        {
            cards += cat->directCards();

            for (FolderCardWidget *folder : cat->folders())
                cards += folder->cards();
        }

        for (AnimeCardWidget *card : cards)
        {
            if (countedCards.contains(card))
                continue;

            countedCards.insert(card);

            // Одно и то же аниме в разных списках считаем один раз
            const int cardId = card->shikimoriId();

            if (cardId > 0)
            {
                if (countedIds.contains(cardId))
                    continue;

                countedIds.insert(cardId);
            }

            ++total;

            // Просмотренным считаем то, что лежит в списке «Просмотрено»
            // или отмечено полностью просмотренным по сериям
            const bool fullyWatched =
                card->episodes() > 0
                && card->airedEpisodes() >= card->episodes();

            if (isCompletedList || fullyWatched)
                ++completed;

            const ShikimoriAnimeInfo info = m_animeInfo.value(card->shikimoriId());

            addCount(kinds, info.kind);

            for (const QString &g : info.genres)
                addCount(genres, g);

            for (const QString &theme : info.themes)
                addCount(themes, theme);

            for (const QString &studio : info.studios)
                addCount(studios, studio);

            if (!info.airedOn.isEmpty())
                addCount(years, info.airedOn.left(4));
        }
    }

    if (bigNumber)
        bigNumber->setText(QString::number(completed));

    auto fill = [this](const QString &objectName,
                       const QHash<QString, int> &hash,
                       const QSet<QString> &skip = QSet<QString>()) {
        QLabel *label = m_statsPage->findChild<QLabel*>(objectName);

        if (!label)
            return;

        QList<QPair<int, QString>> sorted;

        for (auto it = hash.constBegin(); it != hash.constEnd(); ++it)
        {
            if (skip.contains(it.key()))
                continue;

            sorted.append({ it.value(), it.key() });
        }

        std::sort(sorted.begin(), sorted.end(),
                  [](const QPair<int, QString> &a,
                     const QPair<int, QString> &b) {
            if (a.first != b.first)
                return a.first > b.first;

            return a.second < b.second;
        });

        if (sorted.isEmpty())
        {
            label->setText("—");
            return;
        }

        QStringList lines;

        // Показываем всё, без обрезки: страница и так прокручивается
        for (int i = 0; i < sorted.size(); ++i)
        {
            lines << QStringLiteral("%1 — <b>%2</b>")
                         .arg(sorted.at(i).second)
                         .arg(sorted.at(i).first);
        }

        label->setText(lines.join("<br>"));
    };

    auto kindsLabel = [](const QString &kind) {
        if (kind == QLatin1String("tv")) return QStringLiteral("ТВ-сериал");
        if (kind == QLatin1String("movie")) return QStringLiteral("Фильм");
        if (kind == QLatin1String("ova")) return QStringLiteral("OVA");
        if (kind == QLatin1String("ona")) return QStringLiteral("ONA");
        if (kind == QLatin1String("special")) return QStringLiteral("Спешл");
        if (kind == QLatin1String("music")) return QStringLiteral("Клип");
        return kind;
    };

    QHash<QString, int> kindLabels;

    for (auto it = kinds.constBegin(); it != kinds.constEnd(); ++it)
        kindLabels[kindsLabel(it.key())] += it.value();

    fill("StatisticsKinds", kindLabels);
    fill("StatisticsGenres", genres);
    fill("StatisticsThemes", themes);
    fill("StatisticsStudios", studios);
    fill("StatisticsYears", years);

    // ---------- По статусам ----------
    QLabel *statuses = m_statsPage->findChild<QLabel*>("StatisticsStatuses");

    if (statuses)
    {
        QStringList lines;

        for (const ListEntry &e : std::as_const(m_lists))
        {
            int count = 0;

            for (CategoryWidget *cat : e.view->categories())
            {
                count += cat->directCards().size();

                for (FolderCardWidget *folder : cat->folders())
                    count += folder->cards().size();
            }

            if (count > 0)
                lines << QStringLiteral("%1 — <b>%2</b>")
                             .arg(e.name).arg(count);
        }

        statuses->setText(lines.isEmpty() ? QStringLiteral("—")
                                          : lines.join("<br>"));
    }

    Q_UNUSED(total);
}

}

void MainWindow::applyButtonStyle(ListDropButton *button, bool active)
{
    if (button)
        button->setActive(active);
}

// ============================================================
// Поиск записей
// ============================================================

MainWindow::ListEntry *MainWindow::findEntryByButton(ListDropButton *button)
{
    for (ListEntry &e : m_lists)
    {
        if (e.button == button)
            return &e;
    }
    return nullptr;
}

MainWindow::ListEntry *MainWindow::findEntryByView(AnimeListView *view)
{
    for (ListEntry &e : m_lists)
    {
        if (e.view == view)
            return &e;
    }
    return nullptr;
}

MainWindow::ListEntry *MainWindow::findEntryByName(const QString &name)
{
    for (ListEntry &e : m_lists)
    {
        if (e.name == name)
            return &e;
    }
    return nullptr;
}

// ============================================================
// Отложенное сохранение
// ============================================================

void MainWindow::scheduleSave()
{
    if (!m_saveTimer || m_loading)
        return;

    m_saveTimer->start();
}

// ============================================================
// Счётчики
// ============================================================

void MainWindow::updateListCounter(AnimeListView *view)
{
    ListEntry *e = findEntryByView(view);
    if (!e)
        return;

    int count = 0;
    for (CategoryWidget *cat : view->categories())
        count += cat->cardCount();

    QString text = e->name;
    if (count > 0 && e->showCount)
        text += QString(" (%1)").arg(count);

    e->button->setDisplayText(text);
}

void MainWindow::updateAllCounters()
{
    for (const ListEntry &e : std::as_const(m_lists))
        updateListCounter(e.view);
}

// ============================================================
// Подключение сигналов карточки
// ============================================================

void MainWindow::connectCardSignals(AnimeCardWidget *card)
{
    if (!card)
        return;

    connect(card, &AnimeCardWidget::editRequested, this,
            [this, card]() { editCard(card); });

    connect(card, &AnimeCardWidget::deleteRequested, this,
            [this, card]() { deleteCard(card); });

    connect(card, &AnimeCardWidget::extractRequested, this,
            [this, card]() {
                for (const ListEntry &e : std::as_const(m_lists))
                {
                    for (CategoryWidget *c : e.view->categories())
                    {
                        for (FolderCardWidget *fld : c->folders())
                        {
                            if (fld->cards().contains(card))
                            {
                                fld->removeCard(card);
                                c->addCard(card);
                                saveCollection();
                                return;
                            }
                        }
                    }
                }
            });

    connect(card, &AnimeCardWidget::createFolderRequested, this,
            &MainWindow::handleCreateFolder);

    connect(card, &AnimeCardWidget::showDetailsRequested, this,
            [this, card]() { showCardDetails(card); });
}

// ============================================================
// Большая карточка аниме
// ============================================================

void MainWindow::showCardDetails(AnimeCardWidget *card, bool editMode)
{
    if (!card)
        return;

    AnimeDetailsDialog dialog(card, m_network, this, editMode);

    // Значения поменяли прямо в карточке — сохраняем коллекцию
    connect(&dialog, &AnimeDetailsDialog::cardChanged, this, [this]() {
        saveCollection();
        updateAllCounters();
    });

    dialog.exec();
}

// ============================================================
// Подключение сигналов папки
// ============================================================

void MainWindow::connectFolderSignals(FolderCardWidget *folder,
                                      CategoryWidget *cat)
{
    if (!folder || !cat)
        return;

    // ---------- Переименование ----------
    connect(folder, &FolderCardWidget::renameRequested, this,
            [this, folder]() {
                // Переименование прямо на названии папки, без диалога
                folder->startInlineRename();
                saveCollection();
            });

    // ---------- Удаление ----------
    connect(folder, &FolderCardWidget::deleteRequested, this,
            [this, folder, cat]() {
                if (!confirmDelete(
                        "Удалить папку",
                        QString("Удалить папку \"%1\" со всем содержимым?")
                            .arg(folder->name())))
                {
                    return;
                }

                beginUndoStep();

                cat->removeFolder(folder);
                saveCollection();
            });



    // ---------- Любое изменение папки — сохраняем ----------
    connect(folder, &FolderCardWidget::changed, this,
            [this, folder]() {
                scheduleSave();
                refreshSearchForWidget(folder);
            });

    // ---------- Открытие / закрытие ----------
    connect(folder, &FolderCardWidget::openStateChanged, this,
            &MainWindow::handleFolderOpenChanged);

    // После завершения волны открытия возвращаем видимость по фильтру
    connect(folder, &FolderCardWidget::openWaveFinished, this,
            [this]() { applyCurrentFilters(); });
}


// ============================================================
// Масштаб интерфейса
// ============================================================

static const QList<int> &zoomSteps()
{
    static const QList<int> steps {
        70, 80, 90, 100, 110, 125, 150, 175, 200
    };

    return steps;
}

void MainWindow::stepZoom(int direction)
{
    const QList<int> &steps = zoomSteps();

    int index = steps.indexOf(m_zoomPercent);

    if (index < 0)
        index = steps.indexOf(100);

    index = qBound(0, index + direction, int(steps.size()) - 1);

    applyZoom(steps.at(index));
}

void MainWindow::applyZoom(int percent)
{
    const bool changed = (percent != m_zoomPercent);

    m_zoomPercent = percent;

    showZoomOverlay();

    if (!changed)
        return;

    QSettings().setValue("settings/zoom", m_zoomPercent);

    // Применяет масштаб только перезапуск: даём время донажать
    m_zoomApplyTimer->start();
}

void MainWindow::showZoomOverlay()
{
    if (!m_zoomLabel)
        return;

    m_zoomLabel->setText(QString("%1%").arg(m_zoomPercent));
    m_zoomLabel->adjustSize();

    m_zoomLabel->move((width() - m_zoomLabel->width()) / 2,
                      height() - m_zoomLabel->height() - 78);
    m_zoomLabel->raise();
    m_zoomLabel->show();

    m_zoomHideTimer->start();
}




QString MainWindow::getInputText(const QString &title,
                                 const QString &label,
                                 const QString &initialText)
{
    InputDialog dlg(title, label, initialText, this);

    Anim::showDialog(&dlg); // <-- Вместо dlg.exec()

    if (dlg.result() == QDialog::Accepted)
        return dlg.textValue();

    return QString();
}
bool MainWindow::confirmDelete(const QString &title,
                               const QString &text)
{
    QMessageBox box(this);

    box.setWindowTitle(title);
    box.setText(text);
    box.setIcon(QMessageBox::Question);

    QPushButton *yesBtn = box.addButton("Удалить", QMessageBox::YesRole);
    QPushButton *noBtn  = box.addButton("Отмена",  QMessageBox::NoRole);

    box.setDefaultButton(noBtn);   // безопаснее: Enter = Отмена

    box.exec();

    return box.clickedButton() == yesBtn;
}

void MainWindow::handleFolderOpenChanged(FolderCardWidget *folder, bool open)
{
    Q_UNUSED(folder);

    // Просто сохраняем новое состояние папки. setOpen() эмитит и
    // openStateChanged, и changed — отложенное сохранение их склеит
    scheduleSave();

    // Открытие папки показывает все её карточки — возвращаем
    // видимость по текущему поиску и фильтру
    if (open)
        applyCurrentFilters();
}
// ============================================================
// Закрытие
// ============================================================

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Досохраняем всё, что ещё висит в отложенном сохранении
    if (m_saveTimer)
        m_saveTimer->stop();

    saveCollection();

    // Запоминаем размеры и положение окна (в полноэкранном режиме не
    // трогаем сохранённые — иначе запомним размер экрана)
    if (!isFullScreen())
    {
        QSettings settings;

        if (!isMaximized())
            settings.setValue("settings/windowGeometry", saveGeometry());

        // Запоминаем, было ли окно развёрнуто виндовской кнопкой
        settings.setValue("settings/windowMaximized", isMaximized());
    }

    QMainWindow::closeEvent(event);
}
