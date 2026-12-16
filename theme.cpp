#include "theme.h"
#include <QTextStream>
#include <QDir>
#include <QFile>
#include <QSettings>

namespace Theme {

static bool s_darkMode = true;

bool isDark() { return s_darkMode; }
void setDark(bool dark) { s_darkMode = dark; }

namespace Color {
QString Background() { return s_darkMode ? "#161616" : "#f5f6fa"; }
QString Surface() { return s_darkMode ? "#1c1c1c" : "#ffffff"; }
QString SurfaceHover() { return s_darkMode ? "#242424" : "#f0f2f5"; }
QString SurfaceActive() { return s_darkMode ? "#2c2c2c" : "#e4e6eb"; }
QString CardBg() { return s_darkMode ? "#1a1a1a" : "#ffffff"; }
QString DialogBg() { return s_darkMode ? "#1c1c1c" : "#ffffff"; }
QString InputBg() { return s_darkMode ? "#202020" : "#f0f2f5"; }

QString Border() { return s_darkMode ? "#2a2a2a" : "#dcdfe6"; }
QString BorderHover() { return s_darkMode ? "#3a3a3a" : "#c0c4cc"; }
QString BorderActive() { return s_darkMode ? "#4a4a4a" : "#909399"; }
QString BorderDashed() { return s_darkMode ? "#3a3a3a" : "#dcdfe6"; }

QString TextPrimary() { return s_darkMode ? "#e8e8e8" : "#1a1a1a"; }
QString TextSecondary() { return s_darkMode ? "#9a9a9a" : "#606266"; }
QString TextMuted() { return s_darkMode ? "#666666" : "#909399"; }
QString TextDisabled() { return s_darkMode ? "#555555" : "#c0c4cc"; }

QString AccentBg() { return s_darkMode ? "#2c2c2c" : "#e4e6eb"; }
QString AccentHover() { return s_darkMode ? "#353535" : "#d3d6db"; }
QString AccentBlue() { return s_darkMode ? "#2d5a8a" : "#409EFF"; }
QString AccentBlueHover() { return s_darkMode ? "#3a6ea0" : "#66b1ff"; }
QString AccentBlueSoft() { return s_darkMode ? "#1e2a3a" : "#ecf5ff"; }
QString AccentBlueBorder() { return s_darkMode ? "#4a7ab0" : "#b3d8ff"; }
QString AccentText() { return s_darkMode ? "#7fb2e5" : "#2f7fd1"; }

QString FolderBg() { return s_darkMode ? "#243447" : "#e6f0fa"; }
QString FolderBgDarker() { return s_darkMode ? "#1a2634" : "#d0e4f7"; }
QString AccentGreen() { return "#3d6b3d"; }
QString AccentGreenHover() { return "#4a7a4a"; }
QString AccentGreenSoft() { return s_darkMode ? "#1e2e1e" : "#e8f5e9"; }
QString AccentGreenBorder() { return "#5a9d5a"; }

QString Danger() { return "#b04040"; }
QString DangerHover() { return "#c05050"; }
QString Gold() { return "#e6b955"; }
QString Silver() { return "#9a9a9a"; }
QString Overlay() { return "#000000"; }
} // namespace Color

// ============================================================
// Глобальные стили
// ============================================================

QString menuStyle()
{
    return QString(
               "QMenu {"
               "    background-color: %1;"
               "    color: %2;"
               "    border: 1px solid %3;"
               "    padding: 5px;"
               "    border-radius: %4px;"
               "}"
               "QMenu::item {"
               "    padding: 7px 24px;"
               "    border-radius: %5px;"
               "}"
               "QMenu::item:selected {"
               "    background-color: %6;"
               "    color: %7;"
               "}"
               "QMenu::separator {"
               "    height: 1px;"
               "    background: %8;"
               "    margin: 4px 8px;"
               "}"
               )
        .arg(Color::SurfaceHover())
        .arg(Color::TextPrimary())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Size::RadiusSmall)
        .arg(Color::SurfaceActive())
        .arg(Color::TextPrimary())
        .arg(Color::Border())
        ;
}

QString scrollBarStyle()
{
    return QString(
               "QScrollBar:vertical {"
               "    background: transparent;"
               "    width: 10px;"
               "    margin: 0;"
               "}"
               "QScrollBar::handle:vertical {"
               "    background: %1;"
               "    min-height: 30px;"
               "    border-radius: 5px;"
               "    margin: 2px;"
               "}"
               "QScrollBar::handle:vertical:hover {"
               "    background: %2;"
               "}"
               "QScrollBar::add-line:vertical,"
               "QScrollBar::sub-line:vertical {"
               "    height: 0;"
               "}"
               "QScrollBar::add-page:vertical,"
               "QScrollBar::sub-page:vertical {"
               "    background: transparent;"
               "}"
               ""
               "QScrollBar:horizontal {"
               "    background: transparent;"
               "    height: 10px;"
               "    margin: 0;"
               "}"
               "QScrollBar::handle:horizontal {"
               "    background: %1;"
               "    min-width: 30px;"
               "    border-radius: 5px;"
               "    margin: 2px;"
               "}"
               "QScrollBar::handle:horizontal:hover {"
               "    background: %2;"
               "}"
               "QScrollBar::add-line:horizontal,"
               "QScrollBar::sub-line:horizontal {"
               "    width: 0;"
               "}"
               "QScrollBar::add-page:horizontal,"
               "QScrollBar::sub-page:horizontal {"
               "    background: transparent;"
               "}"
               )
        .arg(Color::BorderHover())
        .arg(Color::BorderActive())
        ;
}

// ============================================================
// Диалоги
// ============================================================

QString dialogStyle()
{
    return QString(
               "QDialog {"
               "    background-color: %1;"
               "}"
               "QLabel {"
               "    color: %2;"
               "}"
               )
        .arg(Color::DialogBg())
        .arg(Color::TextPrimary())
        ;
}

QString lineEditStyle()
{
    return QString(
               "QLineEdit {"
               "    background-color: %1;"
               "    color: %2;"
               "    border: 1px solid %3;"
               "    border-radius: %4px;"
               "    padding: 8px 12px;"
               "    font-size: %5px;"
               "    selection-background-color: %6;"
               "}"
               "QLineEdit:focus {"
               "    border: 1px solid %7;"
               "}"
               "QLineEdit:disabled {"
               "    color: %8;"
               "}"
               )
        .arg(Color::InputBg())
        .arg(Color::TextPrimary())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Size::FontM)
        .arg(Color::AccentHover())
        .arg(Color::BorderActive())
        .arg(Color::TextDisabled())
        ;
}

QString listWidgetStyle()
{
    return QString(
               "QListWidget {"
               "    background-color: %1;"
               "    color: %2;"
               "    border: 1px solid %3;"
               "    border-radius: %4px;"
               "    outline: none;"
               "}"
               "QListWidget::item:selected {"
               "    background-color: %5;"
               "}"
               )
        .arg(Color::InputBg())
        .arg(Color::TextPrimary())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Color::AccentHover())
        ;
}



// ============================================================
// Подсветка кнопок без опоры на :hover
// ============================================================
//
// Qt может «потерять» состояние :hover (например, после скрытия оверлея).
// Поэтому все правила :hover дублируются как [apphover="true"] —
// этим свойством управляет наше приложение.

QString withHoverProperty(const QString &qss)
{
    // Уже обработан — повторно не дублируем
    if (qss.contains(QLatin1String("[apphover=")))
        return qss;

    QString result = qss;

    int pos = 0;

    while (pos < qss.size())
    {
        const int open = qss.indexOf('{', pos);

        if (open < 0)
            break;

        const int close = qss.indexOf('}', open);

        if (close < 0)
            break;

        const QString header = qss.mid(pos, open - pos).trimmed();
        const QString body = qss.mid(open + 1, close - open - 1);

        if (header.contains(QLatin1String(":hover")))
        {
            QString pseudo = header;
            pseudo.replace(QLatin1String(":hover"),
                           QLatin1String("[apphover=\"true\"]"));

            result += QStringLiteral("\n%1 { %2 }").arg(pseudo, body);
        }

        pos = close + 1;
    }

    return result;
}

QString dialogButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: %2;"
               "    border: 1px solid %3;"
               "    border-radius: %4px;"
               "    font-size: %5px;"
               "    padding: 8px 18px;"
               "    min-width: 80px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %6;"
               "    border: 1px solid %7;"
               "}"
               "QPushButton:default {"
               "    background-color: %8;"
               "    border: 1px solid %9;"
               "    font-weight: bold;"
               "}"
               "QPushButton:default:hover {"
               "    background-color: %10;"
               "}"
               )
        .arg(Color::TextPrimary())
        .arg(Color::SurfaceHover())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Size::FontM)
        .arg(Color::SurfaceActive())
        .arg(Color::BorderActive())
        .arg(Color::AccentBg())
        .arg(Color::BorderHover())
        .arg(Color::AccentHover())
        ;
}

// ============================================================
// Кнопки главного окна
// ============================================================

QString newListButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: transparent;"
               "    border: none;"
               "    text-align: left;"
               "    padding: 12px;"
               "    font-size: %2px;"
               "    border-radius: %3px;"
               "    outline: none;"
               "}"
               "QPushButton:focus {"
               "    outline: none;"
               "    border: none;"
               "}"
               "QPushButton:hover {"
               "    color: %4;"
               "    background-color: %5;"
               "}"
               )
        .arg(Color::TextSecondary())
        .arg(Size::FontM)
        .arg(Size::RadiusMedium)
        .arg(Color::TextPrimary())
        .arg(Color::SurfaceHover())
        ;
}

QString authButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: %2;"
               "    border: 1px solid %3;"
               "    border-radius: %4px;"
               "    font-size: %5px;"
               "    padding: 8px 12px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %6;"
               "    color: %7;"
               "    border: 1px solid %8;"
               "}"
               "QPushButton:disabled {"
               "    color: %9;"
               "    background-color: %10;"
               "    border: 1px solid %11;"
               "}"
               )
        .arg(Color::TextSecondary())
        .arg(Color::SurfaceHover())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Size::FontM)
        .arg(Color::SurfaceActive())
        .arg(Color::TextPrimary())
        .arg(Color::BorderHover())
        .arg(Color::TextDisabled())
        .arg(Color::Surface())
        .arg(Color::Border())
        ;
}

QString calendarStyle()
{
    return QString(
               "QCalendarWidget QWidget#qt_calendar_navigationbar {"
               "    background-color: %1;"
               "    border-bottom: 1px solid %2;"
               "}"
               "QCalendarWidget QToolButton {"
               "    color: %3;"
               "    background: transparent;"
               "    border: none;"
               "    padding: 4px 8px;"
               "    font-size: %4px;"
               "    font-weight: bold;"
               "}"
               "QCalendarWidget QToolButton:hover {"
               "    background-color: %5;"
               "    border-radius: 6px;"
               "}"
               "QCalendarWidget QToolButton::menu-indicator { image: none; }"
               "QCalendarWidget QSpinBox {"
               "    color: %3;"
               "    background-color: %6;"
               "    border: 1px solid %2;"
               "    border-radius: 6px;"
               "    padding: 2px 4px;"
               "    selection-background-color: %5;"
               "}"
               "QCalendarWidget QAbstractItemView {"
               "    background-color: %6;"
               "    color: %3;"
               "    selection-background-color: %7;"
               "    selection-color: white;"
               "    outline: none;"
               "    font-size: %4px;"
               "}"
               "QCalendarWidget QAbstractItemView:disabled {"
               "    color: %8;"
               "}"
               "QCalendarWidget QWidget {"
               "    background-color: %6;"
               "}"
               "QCalendarWidget QWidget#qt_calendar_navigationbar {"
               "    background-color: %1;"
               "    border-bottom: 1px solid %2;"
               "}"
               "QCalendarWidget QTableView {"
               "    background-color: %6;"
               "    gridline-color: %1;"
               "}"
               "QCalendarWidget QTableView QHeaderView::section,"
               "QCalendarWidget QHeaderView::section {"
               "    background-color: %1;"
               "    color: %9;"
               "    border: none;"
               "    padding: 4px;"
               "    font-size: %10px;"
               "}"
               )
        .arg(Color::Surface())
        .arg(Color::Border())
        .arg(Color::TextPrimary())
        .arg(Size::FontM)
        .arg(Color::SurfaceHover())
        .arg(Color::InputBg())
        .arg(Color::AccentBlue())
        .arg(Color::TextMuted())
        .arg(Color::TextSecondary())
        .arg(Size::FontS)
        ;
}

QString comboBoxStyle()
{
    return QString(
               "QComboBox {"
               "    background-color: %1;"
               "    color: %2;"
               "    border: 1px solid %3;"
               "    border-radius: %4px;"
               "    padding: 6px 10px;"
               "    font-size: %5px;"
               "}"
               "QComboBox:hover {"
               "    border: 1px solid %6;"
               "}"
               "QComboBox::drop-down {"
               "    border: none;"
               "    width: 24px;"
               "}"
               "QComboBox QAbstractItemView {"
               "    background-color: %1;"
               "    color: %2;"
               "    border: 1px solid %3;"
               "    selection-background-color: %6;"
               "    outline: none;"
               "}"
               )
        .arg(Color::InputBg())
        .arg(Color::TextPrimary())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Size::FontM)
        .arg(Color::SurfaceActive())
        ;
}

QString syncButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: white;"
               "    background-color: %1;"
               "    border: 1px solid %2;"
               "    border-radius: %3px;"
               "    font-size: %4px;"
               "    padding: 8px 12px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %5;"
               "}"
               "QPushButton:disabled {"
               "    color: %6;"
               "    background-color: %7;"
               "    border: 1px solid %8;"
               "}"
               )
        .arg(Color::AccentBlue())
        .arg(Color::AccentBlueHover())
        .arg(Size::RadiusMedium)
        .arg(Size::FontM)
        .arg(Color::AccentBlueHover())
        .arg(Color::TextDisabled())
        .arg(Color::Surface())
        .arg(Color::Border())
        ;
}

// ============================================================
// Главное окно
// ============================================================

QString mainWindowStyle()
{
    return QString(
               "QMainWindow {"
               "    background-color: %1;"
               "}"
               "QWidget#CentralWidget {"
               "    background-color: %1;"
               "}"
               )
        .arg(Color::Background())
        ;
}

QString sideBarStyle()
{
    return QString(
               "QWidget#SideBar {"
               "    background-color: %1;"
               "}"
               )
        .arg(Color::Surface())
        ;
}

QString sideBarTitleStyle()
{
    return QString(
               "color: %1;"
               "font-size: %2px;"
               "font-weight: bold;"
               "letter-spacing: 1px;"
               "padding-bottom: 15px;"
               "background: transparent;"
               )
        .arg(Color::TextPrimary())
        .arg(Size::FontXL)
        ;
}

QString pageTitleStyle()
{
    return QString(
               "color: %1;"
               "font-size: %2px;"
               "font-weight: bold;"
               "background: transparent;"
               )
        .arg(Color::TextPrimary())
        .arg(Size::FontXXL)
        ;
}

QString listDropButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: transparent;"
               "    border: none;"
               "    text-align: left;"
               "    padding: 12px;"
               "    font-size: %2px;"
               "    border-radius: %3px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %4;"
               "}"
               )
        .arg(Color::TextSecondary())
        .arg(Size::FontL)
        .arg(Size::RadiusMedium)
        .arg(Color::SurfaceHover())
        ;
}

QString listDropButtonHoverStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: %2;"
               "    border: 1px dashed %3;"
               "    text-align: left;"
               "    padding: 12px;"
               "    font-size: %4px;"
               "    border-radius: %5px;"
               "    outline: none;"
               "}"
               "QPushButton:focus { outline: none; }"
               )
        .arg(Color::TextPrimary())
        .arg(Color::AccentBlueSoft())
        .arg(Color::AccentBlueBorder())
        .arg(Size::FontL)
        .arg(Size::RadiusMedium)
        ;
}

QString primaryButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: %2;"
               "    border: 1px solid %3;"
               "    border-radius: %4px;"
               "    font-size: %5px;"
               "    padding: 8px 16px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %6;"
               "    border: 1px solid %7;"
               "}"
               "QPushButton:disabled {"
               "    color: %8;"
               "    background-color: %9;"
               "    border: 1px solid %10;"
               "}"
               )
        .arg(Color::TextPrimary())
        .arg(Color::SurfaceHover())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Size::FontM)
        .arg(Color::SurfaceActive())
        .arg(Color::BorderHover())
        .arg(Color::TextDisabled())
        .arg(Color::Surface())
        .arg(Color::Border())
        ;
}

QString rightPanelStyle()
{
    return QString(
               "QWidget#RightPanel {"
               "    background-color: %1;"
               "}"
               )
        .arg(Color::Background())
        ;
}

// ============================================================
// Категории
// ============================================================

QString categoryWidgetStyle()
{
    return QString(
               "#CategoryWidget {"
               "    background-color: %1;"
               "    border-radius: %2px;"
               "}"
               )
        .arg(Color::CardBg())
        .arg(Size::RadiusXL)
        ;
}

QString categoryWidgetDropStyle()
{
    return QString(
               "#CategoryWidget {"
               "    background-color: %1;"
               "    border: 1px solid %2;"
               "    border-radius: %3px;"
               "}"
               )
        .arg(Color::CardBg())
        .arg(Color::AccentBlueHover())
        .arg(Size::RadiusXL)
        ;
}

QString categoryHeaderStyle()
{
    return QString(
               "color: %1;"
               "font-size: %2px;"
               "font-weight: bold;"
               "background: transparent;"
               )
        .arg(Color::TextPrimary())
        .arg(Size::FontL)
        ;
}

QString categoryAddButtonStyle()
{
    return QString(
               "QPushButton {"
               "    color: %1;"
               "    background-color: %2;"
               "    border: none;"
               "    border-radius: %3px;"
               "    font-size: 18px;"
               "    font-weight: bold;"
               "    padding-bottom: 2px;"
               "}"
               "QPushButton:hover {"
               "    background-color: %4;"
               "    color: %5;"
               "}"
               )
        .arg(Color::TextSecondary())
        .arg(Color::SurfaceHover())
        .arg(Size::RadiusMedium)
        .arg(Color::SurfaceActive())
        .arg(Color::TextPrimary())
        ;
}

// ============================================================
// Карточка аниме
// ============================================================

QString cardStyle()
{
    return QString(
               "#AnimeCard {"
               "    background-color: %1;"
               "    border: 1px solid %2;"
               "    border-radius: %3px;"
               "}"
               "#AnimeCard:hover {"
               "    border: 1px solid %4;"
               "}"
               )
        .arg(Color::CardBg())
        .arg(Color::Border())
        .arg(Size::RadiusLarge)
        .arg(Color::BorderActive())
        ;
}

QString cardPosterPlaceholderStyle()
{
    return QString(
               "background-color: %1;"
               "border-radius: %2px;"
               "color: %3;"
               "font-size: %4px;"
               )
        .arg(Color::SurfaceActive())
        .arg(Size::RadiusSmall)
        .arg(Color::TextMuted())
        .arg(Size::FontXS)
        ;
}

QString cardTitleStyle()
{
    return QString(
               "color: %1;"
               "font-size: %2px;"
               "font-weight: 500;"
               "background: transparent;"
               )
        .arg(Color::TextPrimary())
        .arg(Size::FontS)
        ;
}

QString scoreBadgeStyle()
{
    return QString(
               "background-color: rgba(0, 0, 0, 200);"
               "color: %1;"
               "font-size: %2px;"
               "font-weight: bold;"
               "padding: 3px 7px;"
               "border-radius: 10px;"
               )
        .arg(Color::Gold())
        .arg(Size::FontS)
        ;
}

QString shikimoriBadgeStyle()
{
    return QString(
               "background-color: rgba(0, 0, 0, 180);"
               "color: %1;"
               "font-size: %2px;"
               "font-weight: bold;"
               "padding: 2px 6px;"
               "border-radius: 9px;"
               )
        .arg(Color::Silver())
        .arg(Size::FontXS)
        ;
}

// ============================================================
// Карточка аниме внутри открытой папки
// ============================================================

QString cardInsideFolderStyle()
{
    return QString(
               "#AnimeCard {"
               "    background-color: transparent;"
               "    border: 1px solid rgba(122, 170, 220, 40);"
               "    border-radius: %1px;"
               "}"
               "#AnimeCard:hover {"
               "    background-color: rgba(255, 255, 255, 12);"
               "    border: 1px solid rgba(122, 170, 220, 100);"
               "}"
               )
        .arg(Size::RadiusLarge)
        ;
}

QString cardInsideFolderHoverStyle()
{
    return cardInsideFolderStyle();
}

// ============================================================
// Папка-карточка
// ============================================================

QString folderCardStyle()
{
    return QString(
               "#FolderCard {"
               "    background-color: %1;"
               "    border: 2px solid %2;"
               "    border-radius: %3px;"
               "}"
               "#FolderCard:hover {"
               "    border: 2px solid %4;"
               "}"
               )
        .arg(Color::CardBg())
        .arg(Color::Border())
        .arg(Size::RadiusLarge)
        .arg(Color::BorderActive())
        ;
}

QString folderCardOpenStyle()
{
    return QString(
               "#FolderCard {"
               "    background-color: %1;"
               "    border: 1px solid rgba(122, 170, 220, 80);"
               "    border-radius: %2px;"
               "}"
               "#FolderCard:hover {"
               "    background-color: %3;"
               "    border: 1px solid rgba(122, 170, 220, 160);"
               "}"
               )
        .arg(Color::FolderBgDarker())
        .arg(Size::RadiusLarge)
        .arg(Color::FolderBg())
        ;
}

QString folderCardDropStyle()
{
    return QString(
               "#FolderCard {"
               "    background-color: %1;"
               "    border: 2px solid %2;"
               "    border-radius: %3px;"
               "}"
               )
        .arg(Color::AccentGreenSoft())
        .arg(Color::AccentGreenBorder())
        .arg(Size::RadiusLarge)
        ;
}

QString folderPosterPlaceholderStyle()
{
    return QString(
               "background-color: %1;"
               "border-radius: %2px;"
               "color: %3;"
               "font-size: 40px;"
               )
        .arg(Color::SurfaceActive())
        .arg(Size::RadiusSmall)
        .arg(Color::TextMuted())
        ;
}

QString folderCountBadgeStyle()
{
    return QString(
               "background-color: %1;"
               "color: %2;"
               "border: 1px solid %3;"
               "font-size: %4px;"
               "font-weight: bold;"
               "padding: 1px 6px;"
               "border-radius: 8px;"
               "min-width: 5px;"
               )
        .arg("#2a2a2a")          // тёмная плашка на постере
        .arg("#ffffff")          // белые цифры — читаются в обеих темах
        .arg(Color::BorderActive())
        .arg(10)
        ;
}

QString folderTitleStyle()
{
    return QString(
               "color: %1;"
               "font-size: %2px;"
               "font-weight: bold;"
               "background: transparent;"
               )
        .arg(Color::TextPrimary())
        .arg(Size::FontS)
        ;
}

// ============================================================
// Кнопка "+ Добавить категорию"
// ============================================================

QString addCategoryButtonStyle()
{
    return QString(
               "QPushButton {"
               "    outline: none;"
               "    color: %1;"
               "    background-color: %2;"
               "    border: 1px dashed %3;"
               "    border-radius: %4px;"
               "    font-size: %5px;"
               "    margin-top: 5px;"
               "}"
               "QPushButton:hover {"
               "    color: %6;"
               "    border: 1px dashed %7;"
               "    background-color: %8;"
               "}"
               )
        .arg(Color::TextSecondary())
        .arg(Color::Surface())
        .arg(Color::BorderDashed())
        .arg(Size::RadiusLarge)
        .arg(Size::FontM)
        .arg(Color::TextPrimary())
        .arg(Color::BorderHover())
        .arg(Color::SurfaceHover())
        ;
}

// ============================================================
// Глобальные диалоги
// ============================================================

QString globalDialogStyle()
{
    return QString(
               // ---------- QInputDialog ----------
               "QInputDialog {"
               "    background-color: %1;"
               "}"
               "QInputDialog QLabel {"
               "    color: %2;"
               "    font-size: %3px;"
               "}"
               "QInputDialog QLineEdit {"
               "    background-color: %4;"
               "    color: %2;"
               "    border: 1px solid %5;"
               "    border-radius: %6px;"
               "    padding: 6px 10px;"
               "    font-size: %3px;"
               "}"
               "QInputDialog QLineEdit:focus {"
               "    border: 1px solid %7;"
               "}"
               ""
               "QDialogButtonBox QPushButton {"
               "    color: %2;"
               "    background-color: %8;"
               "    border: 1px solid %5;"
               "    border-radius: %6px;"
               "    padding: 6px 16px;"
               "    font-size: %3px;"
               "    min-width: 80px;"
               "}"
               "QDialogButtonBox QPushButton:hover {"
               "    background-color: %9;"
               "    border: 1px solid %7;"
               "}"
               "QDialogButtonBox QPushButton:default {"
               "    background-color: %10;"
               "    border: 1px solid %9;"
               "    font-weight: bold;"
               "}"
               "QDialogButtonBox QPushButton:default:hover {"
               "    background-color: %11;"
               "}"
               // ---------- QMessageBox ----------
               "QMessageBox {"
               "    background-color: %1;"
               "}"
               "QMessageBox QLabel {"
               "    color: %2;"
               "    font-size: %3px;"
               "}"
               "QMessageBox QPushButton {"
               "    color: %2;"
               "    background-color: %8;"
               "    border: 1px solid %5;"
               "    border-radius: %6px;"
               "    padding: 6px 16px;"
               "    font-size: %3px;"
               "    min-width: 70px;"
               "}"
               "QMessageBox QPushButton:hover {"
               "    background-color: %9;"
               "    border: 1px solid %7;"
               "}"
               "QMessageBox QPushButton:default {"
               "    background-color: %10;"
               "    border: 1px solid %9;"
               "    font-weight: bold;"
               "}"
               "QMessageBox QPushButton:default:hover {"
               "    background-color: %11;"
               "}"
               )
        .arg(Color::DialogBg())
        .arg(Color::TextPrimary())
        .arg(Size::FontM)
        .arg(Color::InputBg())
        .arg(Color::Border())
        .arg(Size::RadiusMedium)
        .arg(Color::BorderActive())
        .arg(Color::SurfaceHover())
        .arg(Color::SurfaceActive())
        .arg(Color::AccentBg())
        .arg(Color::AccentHover())
        ;
}

} // namespace Theme