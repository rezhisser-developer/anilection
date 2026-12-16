#ifndef THEME_H
#define THEME_H

#include <QString>

// ============================================================
// Единая тема приложения (тёмная)
// ============================================================
//
// Здесь собраны все цвета и размеры. В коде используем
// Theme::Color::TextPrimary(), Theme::Size::RadiusLarge и т.д.
//
// В будущем: функция Theme::scale() для зума, а также
// переключение между тёмной и светлой темой.

namespace Theme {

// ============================================================
// Палитра — цвета
// ============================================================

namespace Color {
QString Background();
QString Surface();
QString SurfaceHover();
QString SurfaceActive();
QString CardBg();
QString DialogBg();
QString InputBg();

QString Border();
QString BorderHover();
QString BorderActive();
QString BorderDashed();

QString TextPrimary();
QString TextSecondary();
QString TextMuted();
QString TextDisabled();

QString AccentBg();
QString AccentHover();
QString AccentBlue();
QString AccentBlueHover();
QString AccentBlueSoft();
QString AccentBlueBorder();
QString AccentText();       // голубой текст на тёмном фоне

QString FolderBg();
QString FolderBgDarker();
QString AccentGreen();
QString AccentGreenHover();
QString AccentGreenSoft();
QString AccentGreenBorder();

QString Danger();
QString DangerHover();
QString Gold();
QString Silver();
QString Overlay();
}

bool isDark();
void setDark(bool dark);

// ============================================================
// Размеры
// ============================================================

namespace Size {

// ---------- Скругления ----------
constexpr int RadiusSmall  = 4;
constexpr int RadiusMedium = 6;
constexpr int RadiusLarge  = 8;
constexpr int RadiusXL     = 12;

// ---------- Отступы ----------
constexpr int SpaceXS = 4;
constexpr int SpaceS  = 8;
constexpr int SpaceM  = 12;
constexpr int SpaceL  = 16;
constexpr int SpaceXL = 24;

// ---------- Карточки ----------
constexpr int CardWidth    = 150;
constexpr int CardHeight   = 256;
constexpr int PosterWidth  = 140;
constexpr int PosterHeight = 200;

// ---------- Размеры шрифтов ----------
constexpr int FontXS = 11;
constexpr int FontS  = 12;
constexpr int FontM  = 13;
constexpr int FontL  = 15;
constexpr int FontXL = 20;
constexpr int FontXXL = 28;

} // namespace Size

// ============================================================
// Готовые стили (возвращают строку для setStyleSheet)
// ============================================================

// Глобальные (применяются ко всему приложению)
QString menuStyle();
QString scrollBarStyle();

// Диалоги
QString dialogStyle();
QString lineEditStyle();
QString listWidgetStyle();
QString dialogButtonStyle();

// Дублирует все правила :hover в виде [apphover="true"] —
// чтобы подсветкой можно было управлять самим, не полагаясь на :hover
QString withHoverProperty(const QString &qss);

// Кнопки основного окна
QString newListButtonStyle();
QString authButtonStyle();
QString syncButtonStyle();

// Выпадающие списки в диалогах — под текущую тему
QString comboBoxStyle();

// Календарь в выборе даты — под текущую тему
QString calendarStyle();

// Главное окно
QString mainWindowStyle();
QString sideBarStyle();
QString sideBarTitleStyle();
QString pageTitleStyle();
QString listDropButtonStyle();
QString listDropButtonHoverStyle();
QString primaryButtonStyle();
QString rightPanelStyle();

// Категории
QString categoryWidgetStyle();
QString categoryWidgetDropStyle();
QString categoryHeaderStyle();
QString categoryAddButtonStyle();

// Карточка аниме
QString cardStyle();
QString cardPosterPlaceholderStyle();
QString cardTitleStyle();
QString scoreBadgeStyle();
QString shikimoriBadgeStyle();

// Карточка аниме внутри открытой папки
QString cardInsideFolderStyle();
QString cardInsideFolderHoverStyle();

// Папка-карточка
QString folderCardStyle();
QString folderCardOpenStyle();           // открытая папка (синяя рамка)
QString folderCardDropStyle();           // подсветка при drop (зелёная)
QString folderPosterPlaceholderStyle();
QString folderCountBadgeStyle();
QString folderTitleStyle();

// Кнопка "+ Добавить категорию"
QString addCategoryButtonStyle();

// Глобальные диалоги
QString globalDialogStyle();

} // namespace Theme

#endif // THEME_H