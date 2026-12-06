#include "settingsdialog.h"
#include "theme.h"
#include "animations.h"

#include <QGridLayout>
#include <QSizePolicy>
#include <QScrollArea>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QStackedWidget>
#include <QLabel>
#include <QCheckBox>
#include <QSettings>
#include <QDesktopServices>
#include <QUrl>
#include <QStandardPaths>
#include <QDir>
#include <QComboBox>
#include <QMessageBox>
#include <QProcess>
#include <QApplication>
#include <QButtonGroup>
#include <QFileDialog>

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Настройки");
    setFixedSize(760, 620);

    setStyleSheet(Theme::dialogStyle());

    QHBoxLayout *mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // --------------------------------------------------------
    // ЛЕВАЯ ПАНЕЛЬ (Меню)
    // --------------------------------------------------------
    QWidget *leftPanel = new QWidget(this);
    leftPanel->setFixedWidth(200);
    leftPanel->setStyleSheet(QString("background-color: %1; border-right: 1px solid %2;")
                                 .arg(Theme::Color::Surface(), Theme::Color::Border()));

    QVBoxLayout *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(10, 20, 10, 20);
    leftLayout->setSpacing(5);

    auto createMenuBtn = [this, leftLayout](const QString &text) {
        QPushButton *btn = new QPushButton(text, this);
        btn->setFixedHeight(36);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setStyleSheet(QString(
                               "QPushButton {"
                               "    color: %1; background: transparent; border: none;"
                               "    text-align: left; padding-left: 15px; font-size: %2px; border-radius: 6px;"
                               "}"
                               "QPushButton:hover { background-color: %3; }"
                               "QPushButton:checked { background-color: %4; color: %5; font-weight: bold; }"
                               ).arg(Theme::Color::TextSecondary(),
                                    QString::number(Theme::Size::FontM),
                                    Theme::Color::SurfaceHover(),
                                    Theme::Color::SurfaceActive(),
                                    Theme::Color::TextPrimary()));
        btn->setCheckable(true);
        leftLayout->addWidget(btn);
        return btn;
    };

    m_btnGeneral = createMenuBtn("Общие");
    m_btnPerformance = createMenuBtn("Производительность");
    m_btnData = createMenuBtn("Данные");
    m_btnKeys = createMenuBtn("Сочетания клавиш");
    m_btnAbout = createMenuBtn("О приложении");
    leftLayout->addStretch();

    mainLayout->addWidget(leftPanel);

    // --------------------------------------------------------
    // ПРАВАЯ ПАНЕЛЬ (Контент)
    // --------------------------------------------------------
    QWidget *rightPanel = new QWidget(this);
    rightPanel->setStyleSheet(QString("background-color: %1;").arg(Theme::Color::DialogBg()));
    QVBoxLayout *rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(30, 30, 30, 30);

    m_stack = new QStackedWidget(this);
    rightLayout->addWidget(m_stack);

    createGeneralPage();
    createPerformancePage();
    createDataPage();
    createKeysPage();
    createAboutPage();

    mainLayout->addWidget(rightPanel, 1);

    // --------------------------------------------------------
    // Логика переключения
    // --------------------------------------------------------
    connect(m_btnGeneral, &QPushButton::clicked, this, [this]() { updateMenuButtons(0); });
    connect(m_btnPerformance, &QPushButton::clicked, this, [this]() { updateMenuButtons(1); });
    connect(m_btnData, &QPushButton::clicked, this, [this]() { updateMenuButtons(2); });
    connect(m_btnKeys, &QPushButton::clicked, this, [this]() { updateMenuButtons(3); });
    connect(m_btnAbout, &QPushButton::clicked, this, [this]() { updateMenuButtons(4); });

    updateMenuButtons(0);
}

void SettingsDialog::updateMenuButtons(int index)
{
    m_btnGeneral->setChecked(index == 0);
    m_btnPerformance->setChecked(index == 1);
    m_btnData->setChecked(index == 2);
    m_btnKeys->setChecked(index == 3);
    m_btnAbout->setChecked(index == 4);
    m_stack->setCurrentIndex(index);
}

void SettingsDialog::createGeneralPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(20);

    QLabel *title = new QLabel("Общие настройки", page);
    title->setStyleSheet(QString("color: %1; font-size: %2px; font-weight: bold;")
                             .arg(Theme::Color::TextPrimary(), QString::number(Theme::Size::FontXL)));
    layout->addWidget(title);

    // ========================================================
    // 1. ВЫБОР ТЕМЫ (Идет первым)
    // ========================================================
    QLabel *themeLabel = new QLabel("Тема оформления:", page);
    themeLabel->setStyleSheet(QString("color: %1; font-size: %2px;")
                                  .arg(Theme::Color::TextPrimary(), QString::number(Theme::Size::FontM)));
    layout->addWidget(themeLabel);

    QWidget *toggleContainer = new QWidget(page);
    QHBoxLayout *toggleLayout = new QHBoxLayout(toggleContainer);
    toggleLayout->setContentsMargins(0, 0, 0, 0);
    toggleLayout->setSpacing(0);
    toggleLayout->setAlignment(Qt::AlignLeft);

    QPushButton *btnDark = new QPushButton("Темная", toggleContainer);
    QPushButton *btnLight = new QPushButton("Светлая", toggleContainer);

    btnDark->setCheckable(true);
    btnLight->setCheckable(true);
    btnDark->setCursor(Qt::PointingHandCursor);
    btnLight->setCursor(Qt::PointingHandCursor);

    QString btnBaseStyle =
        "QPushButton {"
        "    background-color: %1; color: %2; border: 1px solid %3;"
        "    padding: 8px 24px; font-size: %4px;"
        "}"
        "QPushButton:checked {"
        "    background-color: %5; color: #ffffff; border: 1px solid %5;"
        "}"
        "QPushButton:hover:!checked {"
        "    background-color: %6;"
        "}";

    btnDark->setStyleSheet(QString(btnBaseStyle).arg(Theme::Color::InputBg(), Theme::Color::TextPrimary(), Theme::Color::Border())
                               .arg(Theme::Size::FontM).arg(Theme::Color::AccentBlue(), Theme::Color::SurfaceHover())
                           + "QPushButton { border-top-left-radius: 6px; border-bottom-left-radius: 6px; border-right: none; }");

    btnLight->setStyleSheet(QString(btnBaseStyle).arg(Theme::Color::InputBg(), Theme::Color::TextPrimary(), Theme::Color::Border())
                                .arg(Theme::Size::FontM).arg(Theme::Color::AccentBlue(), Theme::Color::SurfaceHover())
                            + "QPushButton { border-top-right-radius: 6px; border-bottom-right-radius: 6px; }");

    QButtonGroup *themeGroup = new QButtonGroup(page);
    themeGroup->addButton(btnDark, 0);
    themeGroup->addButton(btnLight, 1);
    themeGroup->setExclusive(true);

    if (Theme::isDark()) btnDark->setChecked(true);
    else btnLight->setChecked(true);

    toggleLayout->addWidget(btnDark);
    toggleLayout->addWidget(btnLight);
    layout->addWidget(toggleContainer);

    connect(themeGroup, &QButtonGroup::idClicked, this, [this, themeGroup, btnDark, btnLight](int id) {
        bool isDark = (id == 0);
        if (Theme::isDark() == isDark) return;

        QMessageBox box(this);
        box.setWindowTitle("Смена темы");
        box.setText("Для применения новой темы anilection будет перезапущен.\nПродолжить?");
        box.setIcon(QMessageBox::Question);
        box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        box.setDefaultButton(QMessageBox::Yes);
        box.button(QMessageBox::Yes)->setText("Да");
        box.button(QMessageBox::No)->setText("Нет");

        if (box.exec() == QMessageBox::Yes) {
            Theme::setDark(isDark);
            QSettings s;
            s.setValue("settings/theme", isDark ? "dark" : "light");
            qApp->quit();
            QProcess::startDetached(QCoreApplication::applicationFilePath(), QCoreApplication::arguments());
        } else {
            themeGroup->blockSignals(true);
            if (Theme::isDark()) btnDark->setChecked(true);
            else btnLight->setChecked(true);
            themeGroup->blockSignals(false);
        }
    });

    // ---------- Полноэкранный режим ----------
    QCheckBox *fullscreenBox = new QCheckBox("Полноэкранный режим", page);
    fullscreenBox->setChecked(
        QSettings().value("settings/fullscreen", false).toBool());
    fullscreenBox->setStyleSheet(QString(
                                     "QCheckBox { color: %1; font-size: %2px; spacing: 10px; margin-top: 10px; }"
                                     "QCheckBox::indicator { width: 18px; height: 18px; border-radius: 4px; border: 1px solid %3; background: %4; }"
                                     "QCheckBox::indicator:checked { background-color: %5; border: 1px solid %5; }"
                                     ).arg(Theme::Color::TextPrimary(),
                                          QString::number(Theme::Size::FontM),
                                          Theme::Color::Border(),
                                          Theme::Color::InputBg(),
                                          Theme::Color::AccentBlue()));

    connect(fullscreenBox, &QCheckBox::toggled, this, [this](bool on) {
        QSettings().setValue("settings/fullscreen", on);
        emit fullscreenChanged(on);
    });

    layout->addWidget(fullscreenBox);

    // Прижимаем всё наверх
    layout->addStretch();

    m_stack->addWidget(page);
}

// ============================================================
// Производительность
// ============================================================

void SettingsDialog::createPerformancePage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);

    QLabel *title = new QLabel("Производительность", page);
    title->setStyleSheet(QString("color: %1; font-size: %2px; font-weight: bold;")
                             .arg(Theme::Color::TextPrimary(),
                                  QString::number(Theme::Size::FontXL)));
    layout->addWidget(title);

    QLabel *desc = new QLabel(
        "Настройки анимаций и плавности интерфейса.", page);
    desc->setWordWrap(true);
    desc->setStyleSheet(QString("color: %1; font-size: %2px;")
                            .arg(Theme::Color::TextSecondary(),
                                 QString::number(Theme::Size::FontM)));
    layout->addWidget(desc);

    QSettings settings;
    bool animEnabled = settings.value("settings/animations", true).toBool();
    int  currentFps   = settings.value("settings/animationsFps", 170).toInt();

    // ========================================================
    // 1. Включение анимаций
    // ========================================================
    m_animCheckBox = new QCheckBox("Включить анимации интерфейса", page);
    m_animCheckBox->setChecked(animEnabled);
    m_animCheckBox->setStyleSheet(QString(
                                      "QCheckBox { color: %1; font-size: %2px; spacing: 10px; }"
                                      "QCheckBox::indicator { width: 18px; height: 18px; border-radius: 4px; border: 1px solid %3; background: %4; }"
                                      "QCheckBox::indicator:checked { background-color: %5; border: 1px solid %5; }"
                                      ).arg(Theme::Color::TextPrimary(),
                                           QString::number(Theme::Size::FontM),
                                           Theme::Color::Border(),
                                           Theme::Color::InputBg(),
                                           Theme::Color::AccentBlue()));

    layout->addWidget(m_animCheckBox);

    // ========================================================
    // 2. Частота кадров анимаций
    // ========================================================
    QLabel *fpsLabel = new QLabel("Частота кадров анимаций:", page);
    fpsLabel->setStyleSheet(QString("color: %1; font-size: %2px; margin-top: 8px;")
                                .arg(Theme::Color::TextPrimary(),
                                     QString::number(Theme::Size::FontM)));
    layout->addWidget(fpsLabel);

    m_fpsContainer = new QWidget(page);
    QHBoxLayout *fpsLayout = new QHBoxLayout(m_fpsContainer);
    fpsLayout->setContentsMargins(0, 0, 0, 0);
    fpsLayout->setSpacing(0);
    fpsLayout->setAlignment(Qt::AlignLeft);

    QString fpsStyle =
        "QPushButton {"
        "    background-color: %1; color: %2; border: 1px solid %3;"
        "    padding: 8px 18px; font-size: %4px;"
        "}"
        "QPushButton:checked {"
        "    background-color: %5; color: #ffffff; border: 1px solid %5;"
        "}"
        "QPushButton:hover:!checked {"
        "    background-color: %6;"
        "}"
        "QPushButton:disabled { color: %7; }";

    const QString baseStyle = QString(fpsStyle)
                                  .arg(Theme::Color::InputBg(),
                                       Theme::Color::TextPrimary(),
                                       Theme::Color::Border())
                                  .arg(Theme::Size::FontM)
                                  .arg(Theme::Color::AccentBlue(),
                                       Theme::Color::SurfaceHover(),
                                       Theme::Color::TextDisabled())
                              + QString("QPushButton:disabled:checked {"
                                        " background-color: %1; color: %2;"
                                        " border: 1px solid %3; }")
                                    .arg(Theme::Color::InputBg(),
                                         Theme::Color::TextDisabled(),
                                         Theme::Color::Border());

    struct FpsOption { int fps; QString text; int radiusLeft; int radiusRight; };

    const QList<FpsOption> options = {
        { 60,  "60 fps",  6, 0 },
        { 170, "170 fps", 0, 0 },
        { 250, "250 fps", 0, 6 }
    };

    QButtonGroup *fpsGroup = new QButtonGroup(page);
    fpsGroup->setExclusive(true);

    for (int i = 0; i < options.size(); ++i)
    {
        const FpsOption &option = options.at(i);

        QPushButton *btn = new QPushButton(option.text, m_fpsContainer);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setChecked(option.fps == currentFps);

        QString radius;

        if (option.radiusLeft > 0)
            radius = "QPushButton { border-top-left-radius: 6px; border-bottom-left-radius: 6px; border-right: none; }";
        else if (option.radiusRight > 0)
            radius = "QPushButton { border-top-right-radius: 6px; border-bottom-right-radius: 6px; }";
        else
            radius = "QPushButton { border-right: none; }";

        btn->setStyleSheet(baseStyle + radius);

        fpsGroup->addButton(btn, i);
        fpsLayout->addWidget(btn);
    }

    layout->addWidget(m_fpsContainer);

    QLabel *fpsHint = new QLabel(
        "Частота обновления анимаций. Подбирайте под свой монитор: "
        "60 — обычный, 170 — для 144–180 Гц, 250 — для 240 Гц и выше.\n"
        "Чем выше частота, тем плавнее движение, но тем больше нагрузка.",
        page);
    fpsHint->setWordWrap(true);
    fpsHint->setStyleSheet(QString("color: %1; font-size: %2px;")
                               .arg(Theme::Color::TextMuted(),
                                    QString::number(Theme::Size::FontS)));
    layout->addWidget(fpsHint);

    // Применение частоты кадров
    connect(fpsGroup, &QButtonGroup::idClicked, this,
            [this, options](int id) {
                if (id < 0 || id >= options.size())
                    return;

                const int fps = options.at(id).fps;
                Anim::setFrameRate(fps);

                QSettings s;
                s.setValue("settings/animationsFps", fps);
            });

    // При выключенных анимациях настройка частоты не имеет смысла
    m_fpsContainer->setEnabled(animEnabled);
    fpsLabel->setEnabled(animEnabled);
    fpsHint->setEnabled(animEnabled);

    connect(m_animCheckBox, &QCheckBox::toggled, this,
            [this, fpsLabel, fpsHint](bool checked) {
                Anim::setEnabled(checked);

                QSettings s;
                s.setValue("settings/animations", checked);

                m_fpsContainer->setEnabled(checked);
                fpsLabel->setEnabled(checked);
                fpsHint->setEnabled(checked);
            });

    layout->addStretch();

    m_stack->addWidget(page);
}
void SettingsDialog::createDataPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(15);

    QLabel *title = new QLabel("Данные приложения", page);
    title->setStyleSheet(QString("color: %1; font-size: %2px; font-weight: bold;")
                             .arg(Theme::Color::TextPrimary(), QString::number(Theme::Size::FontXL)));
    layout->addWidget(title);

    QLabel *desc = new QLabel("Здесь хранятся ваша коллекция (collection.json) и постеры.", page);
    desc->setStyleSheet(QString("color: %1; font-size: %2px;")
                            .arg(Theme::Color::TextSecondary(), QString::number(Theme::Size::FontM)));
    desc->setWordWrap(true);
    layout->addWidget(desc);

    // Текущий путь
    QSettings settings;
    QString path = settings.value("settings/customDataDir").toString();
    if (path.isEmpty()) {
        path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }

    QLabel *pathLabel = new QLabel(path, page);
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pathLabel->setStyleSheet(QString(
                                 "background-color: %1; color: %2; padding: 10px; border-radius: 6px; border: 1px solid %3; font-family: monospace;"
                                 ).arg(Theme::Color::InputBg(), Theme::Color::TextPrimary(), Theme::Color::Border()));
    pathLabel->setWordWrap(true);
    layout->addWidget(pathLabel);

    // Кнопки управления
    QHBoxLayout *btnLayout = new QHBoxLayout();

    QPushButton *openBtn = new QPushButton("Открыть папку", page);
    openBtn->setFixedSize(140, 36);
    openBtn->setCursor(Qt::PointingHandCursor);
    openBtn->setStyleSheet(Theme::primaryButtonStyle());

    connect(openBtn, &QPushButton::clicked, this, [path]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });
    btnLayout->addWidget(openBtn);

    QPushButton *changeBtn = new QPushButton("Изменить...", page);
    changeBtn->setFixedSize(140, 36);
    changeBtn->setCursor(Qt::PointingHandCursor);
    changeBtn->setStyleSheet(Theme::primaryButtonStyle());

    connect(changeBtn, &QPushButton::clicked, this, [this, path]() {
        QString newPath = QFileDialog::getExistingDirectory(this, "Выберите папку для сохранения данных");
        if (newPath.isEmpty() || newPath == path) return;

        // Простейшая логика миграции
        QDir dir(path);
        QDir newDir(newPath);

        // 1. Копируем JSON
        QString jsonFile = dir.filePath("collection.json");
        if (QFile::exists(jsonFile)) {
            QFile::copy(jsonFile, newDir.filePath("collection.json"));
        }

        // 2. Копируем папки posters и thumbs (через QProcess или QDirIterator было бы надежнее,
        // но для простоты и надежности на разных ОС просто предупредим пользователя)

        // Сохраняем настройку
        QSettings s;
        s.setValue("settings/customDataDir", newPath);

        QMessageBox::information(this, "Успех",
                                 "Новый путь сохранен. Для применения изменений приложение будет перезапущено.\n"
                                 "(Файл collection.json скопирован. Постеры перенесите вручную, если это необходимо, или заново откройте приложение).");

        qApp->quit();
        QProcess::startDetached(QCoreApplication::applicationFilePath(), QCoreApplication::arguments());
    });
    btnLayout->addWidget(changeBtn);
    btnLayout->addStretch();

    layout->addLayout(btnLayout);

    // ========================================================
    // Экспорт / импорт коллекции
    // ========================================================
    QLabel *ioTitle = new QLabel("Экспорт и импорт", page);
    ioTitle->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold; margin-top: 12px;")
            .arg(Theme::Color::TextPrimary(),
                 QString::number(Theme::Size::FontL)));
    layout->addWidget(ioTitle);

    QLabel *ioDesc = new QLabel(
        "MAL XML — универсальный формат для MyAnimeList, AniList и Shikimori.\n"
        "CSV — таблица для Excel. Резервная копия — все списки и папки.\n"
        "«Обновить постеры» перекачивает картинки в исходном качестве.",
        page);
    ioDesc->setWordWrap(true);
    ioDesc->setStyleSheet(
        QString("color: %1; font-size: %2px;")
            .arg(Theme::Color::TextSecondary(),
                 QString::number(Theme::Size::FontS)));
    layout->addWidget(ioDesc);

    QHBoxLayout *ioButtons = new QHBoxLayout();
    ioButtons->setSpacing(10);

    QPushButton *exportBtn = new QPushButton("Экспорт...", page);
    exportBtn->setFixedSize(140, 36);
    exportBtn->setCursor(Qt::PointingHandCursor);
    exportBtn->setStyleSheet(Theme::primaryButtonStyle());

    connect(exportBtn, &QPushButton::clicked, this, [this]() {
        emit exportRequested();
    });

    ioButtons->addWidget(exportBtn);

    QPushButton *importBtn = new QPushButton("Импорт...", page);
    importBtn->setFixedSize(140, 36);
    importBtn->setCursor(Qt::PointingHandCursor);
    importBtn->setStyleSheet(Theme::primaryButtonStyle());

    connect(importBtn, &QPushButton::clicked, this, [this]() {
        emit importRequested();
    });

    ioButtons->addWidget(importBtn);
    ioButtons->addStretch();

    layout->addLayout(ioButtons);

    // Перекачивание постеров — отдельной строкой, чтобы подписи не резались
    QHBoxLayout *refreshRow = new QHBoxLayout();
    refreshRow->setSpacing(10);

    QPushButton *refreshBtn = new QPushButton("Обновить постеры", page);
    refreshBtn->setFixedSize(170, 36);
    refreshBtn->setCursor(Qt::PointingHandCursor);
    refreshBtn->setStyleSheet(Theme::primaryButtonStyle());
    refreshBtn->setToolTip(
        "Перекачать постеры всей коллекции в исходном качестве");

    connect(refreshBtn, &QPushButton::clicked, this, [this]() {
        emit refreshPostersRequested();
    });

    refreshRow->addWidget(refreshBtn);
    refreshRow->addStretch();

    layout->addLayout(refreshRow);

    layout->addStretch();

    m_stack->addWidget(page);
}
void SettingsDialog::createAboutPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    layout->addStretch();

    QLabel *title = new QLabel("anilection", page);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(QString("color: %1; font-size: 32px; font-weight: bold;")
                             .arg(Theme::Color::TextPrimary()));

    QLabel *version = new QLabel("Версия 1.0.0", page);
    version->setAlignment(Qt::AlignCenter);
    version->setStyleSheet(QString("color: %1; font-size: %2px;")
                               .arg(Theme::Color::TextSecondary(), QString::number(Theme::Size::FontM)));

    QLabel *madeBy = new QLabel("Сделано с любовью к аниме 🍿", page);
    madeBy->setAlignment(Qt::AlignCenter);
    madeBy->setStyleSheet(QString("color: %1; font-size: %2px; margin-top: 20px;")
                              .arg(Theme::Color::TextMuted(), QString::number(Theme::Size::FontS)));

    layout->addWidget(title);
    layout->addWidget(version);
    layout->addWidget(madeBy);
    layout->addStretch();

    m_stack->addWidget(page);
}

void SettingsDialog::createKeysPage()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);

    QLabel *title = new QLabel("Сочетания клавиш", page);
    title->setStyleSheet(QString("color: %1; font-size: %2px; font-weight: bold;")
                             .arg(Theme::Color::TextPrimary(),
                                  QString::number(Theme::Size::FontXL)));

    QLabel *desc = new QLabel(
        "Все горячие клавиши приложения. Работают в главном окне.", page);
    desc->setStyleSheet(QString("color: %1; font-size: %2px;")
                            .arg(Theme::Color::TextSecondary(),
                                 QString::number(Theme::Size::FontM)));

    layout->addWidget(title);
    layout->addWidget(desc);
    layout->addSpacing(4);

    const QList<QPair<QString, QString>> keys = {
        { "Ctrl+Z",           "Отменить последнее действие" },
        { "Ctrl+Shift+Z",     "Повторить отменённое (ещё Ctrl+Y)" },
        { "Ctrl+C",           "Копировать выделенное / карточку под курсором" },
        { "Ctrl+X",           "Вырезать выделенное / карточку под курсором" },
        { "Ctrl+V",           "Вставить в место под курсором" },
        { "Delete",           "Удалить выделенное или то, что под курсором" },
        { "Ctrl+A",           "Выделить всё в текущем списке" },
        { "Space",            "Открыть карточку под курсором" },
        { "F2",               "Переименовать папку / категорию / список" },
        { "F11",              "Полноэкранный режим (выход — F11 или Esc)" },
        { "Ctrl+F",           "Перейти к поиску" },
        { "Ctrl+N",           "Добавить аниме" },
        { "Ctrl+Shift+N",     "Новый список" },
        { "Ctrl+Shift+C",     "Открыть/закрыть фильтры" },
        { "Ctrl+S",           "Сохранить сейчас" },
        { "Ctrl+Shift+S",     "Синхронизация с Shikimori" },
        { "Ctrl+Tab",         "Следующий список" },
        { "Ctrl+Shift+Tab",   "Предыдущий список" },
        { "Alt+Left / Right", "Предыдущий / следующий список" },
        { "Ctrl+1 ... Ctrl+9","Перейти к списку по номеру" },
        { "Ctrl+= / Ctrl+-",  "Увеличить / уменьшить масштаб карточек" },
        { "Ctrl+0",           "Сбросить масштаб" },
        { "Esc",              "Снять выделение / выйти из полного экрана" },
    };

    QGridLayout *grid = new QGridLayout();
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(7);

    int row = 0;

    for (const auto &pair : keys)
    {
        QLabel *keyLabel = new QLabel(pair.first, page);
        keyLabel->setMinimumWidth(150);
        keyLabel->setAlignment(Qt::AlignCenter);
        keyLabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        keyLabel->setStyleSheet(
            QString("color: %1; background-color: %2; border: 1px solid %3;"
                    " border-radius: 5px; padding: 3px 8px; font-weight: bold;"
                    " font-family: Consolas, monospace; font-size: %4px;")
                .arg(Theme::Color::TextPrimary(),
                     Theme::Color::Surface(),
                     Theme::Color::Border(),
                     QString::number(Theme::Size::FontS)));

        QLabel *actionLabel = new QLabel(pair.second, page);
        actionLabel->setMinimumWidth(320);
        actionLabel->setWordWrap(true);
        actionLabel->setStyleSheet(QString("color: %1; font-size: %2px;")
                                       .arg(Theme::Color::TextSecondary(),
                                            QString::number(Theme::Size::FontM)));

        grid->addWidget(keyLabel, row, 0, Qt::AlignLeft | Qt::AlignTop);
        grid->addWidget(actionLabel, row, 1);

        row++;
    }

    grid->setColumnStretch(1, 1);

    // Сочетаний много — страница прокручивается, а клавиши
    // имеют фиксированную ширину, чтобы текст не обрезался
    QScrollArea *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea { background: transparent; }");

    QWidget *content = new QWidget(scroll);
    content->setStyleSheet("background: transparent;");

    QVBoxLayout *contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 8, 0);
    contentLayout->addLayout(grid);
    contentLayout->addStretch();

    scroll->setWidget(content);

    layout->addWidget(scroll, 1);

    m_stack->addWidget(page);
}
