#include "mainwindow.h"
#include "collectionstore.h"
#include "theme.h"

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QEvent>
#include <QIcon>
#include <QLockFile>
#include <QMessageBox>
#include <QSettings>
#include <QWidget>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

// ============================================================
// Полоса окна Windows в тон темы
// ============================================================
//
// Верхнюю полосу с кнопками «свернуть / развернуть / закрыть» рисует
// не Qt, а Windows (DWM). Поэтому её цвет задаём напрямую через dwmapi:
//  - Windows 11 — точные цвета нашей палитры (шапка, текст, рамка);
//  - Windows 10 — системный тёмный вариант для тёмной темы.
//
// dwmapi грузим через LoadLibrary, чтобы не тянуть лишнюю
// зависимость в сборку.

#ifdef Q_OS_WIN
static void applyWindowFrameTheme(HWND hwnd, bool dark)
{
    if (!hwnd)
        return;

    HMODULE dwmapi = ::LoadLibraryW(L"dwmapi.dll");

    if (!dwmapi)
        return;

    using DwmSetWindowAttributeFn =
        HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD);

    auto setAttribute = reinterpret_cast<DwmSetWindowAttributeFn>(
        reinterpret_cast<void *>(
            ::GetProcAddress(dwmapi, "DwmSetWindowAttribute")));

    if (setAttribute)
    {
        BOOL value = dark ? TRUE : FALSE;

        // 20 — DWMWA_USE_IMMERSIVE_DARK_MODE (Windows 10 20H1+),
        // 19 — тот же атрибут в более старых сборках
        if (FAILED(setAttribute(hwnd, 20, &value, sizeof(value))))
            setAttribute(hwnd, 19, &value, sizeof(value));

        // Windows 11: подгоняем шапку под палитру приложения
        const DWORD attrBorder  = 34;   // DWMWA_BORDER_COLOR
        const DWORD attrCaption = 35;   // DWMWA_CAPTION_COLOR
        const DWORD attrText    = 36;   // DWMWA_TEXT_COLOR

        auto toColorRef = [](const QString &css) -> DWORD {
            const QColor color(css);

            return static_cast<DWORD>(color.red())
                   | (static_cast<DWORD>(color.green()) << 8)
                   | (static_cast<DWORD>(color.blue()) << 16);
        };

        const DWORD caption = toColorRef(Theme::Color::Background());
        const DWORD text    = toColorRef(Theme::Color::TextPrimary());
        const DWORD border  = toColorRef(Theme::Color::Border());

        setAttribute(hwnd, attrCaption, &caption, sizeof(caption));
        setAttribute(hwnd, attrText,    &text,    sizeof(text));
        setAttribute(hwnd, attrBorder,  &border,  sizeof(border));

        // Windows не всегда сразу перерисовывает шапку после смены
        // атрибутов — просим пересчитать рамку
        ::SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER
                           | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    ::FreeLibrary(dwmapi);
}

// Красим каждое окно приложения, включая диалоги: ловим QEvent::Show
// у всех виджетов и, если это самостоятельное окно, задаём цвет рамки.
class WindowFrameThemeFilter : public QObject
{
public:
    explicit WindowFrameThemeFilter(bool dark, QObject *parent = nullptr)
        : QObject(parent),
        m_dark(dark)
    {
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Show)
        {
            if (auto *widget = qobject_cast<QWidget *>(watched))
            {
                const Qt::WindowType type = widget->windowType();

                // Меню и подсказки не имеют системной рамки — не трогаем
                if (widget->isWindow()
                    && (type == Qt::Window
                        || type == Qt::Dialog
                        || type == Qt::Tool
                        || type == Qt::SplashScreen))
                {
                    applyWindowFrameTheme(
                        reinterpret_cast<HWND>(widget->winId()),
                        m_dark
                        );
                }
            }
        }

        return QObject::eventFilter(watched, event);
    }

private:
    bool m_dark;
};
#endif

int main(int argc, char *argv[])
{
    QApplication::setOrganizationName("anilection");
    QApplication::setApplicationName("anilection");

    // ========================================================
    // Масштаб интерфейса (Ctrl + / Ctrl -)
    // ========================================================
    // Qt читает QT_SCALE_FACTOR только при создании QApplication,
    // поэтому переменную окружения ставим до него
    {
        QSettings zoomSettings;
        const int zoom = qBound(60, zoomSettings.value("settings/zoom", 100).toInt(), 200);

        if (zoom == 100)
        {
            qunsetenv("QT_SCALE_FACTOR");
        }
        else
        {
            qputenv("QT_SCALE_FACTOR",
                    QByteArray::number(zoom / 100.0, 'f', 2));
        }
    }

    QApplication app(argc, argv);

    // Иконка окна и диалогов (файл встроен в exe ресурсом)
    app.setWindowIcon(QIcon(":/anilection_512.png"));

    // ========================================================
    // Один экземпляр приложения
    // ========================================================
    // Два окна делят один collection.json, и при закрытии одно
    // затирает изменения другого. Лучше этого не допускать.
    QDir dataDir(CollectionStore::dataDir());

    if (!dataDir.exists())
        dataDir.mkpath(".");

    QLockFile instanceLock(
        dataDir.filePath(QStringLiteral("anilection.lock")));
    instanceLock.setStaleLockTime(0);

    if (!instanceLock.tryLock(200))
    {
        QMessageBox::information(
            nullptr, "anilection",
            "anilection уже запущен.\n\n"
            "Закройте другое окно приложения: две копии будут "
            "перезаписывать коллекцию друг друга.");
        return 0;
    }

    // ========================================================
    // Глобальные стили (меню и скроллбары — везде)
    // ========================================================
    QSettings settings;
    bool isDark = settings.value("settings/theme", "dark").toString() == "dark";
    Theme::setDark(isDark);

    qApp->setStyleSheet(
        Theme::menuStyle()
        + Theme::scrollBarStyle()
        + Theme::globalDialogStyle()
        );

#ifdef Q_OS_WIN
    // Системную полосу окна красим в цвет темы — для всех окон сразу
    qApp->installEventFilter(
        new WindowFrameThemeFilter(Theme::isDark(), qApp)
        );
#endif

    MainWindow w;

    // Полноэкранный режим и «развернутость» запоминаем между запусками
    if (settings.value("settings/fullscreen", false).toBool())
    {
        w.showFullScreen();
    }
    else if (settings.value("settings/windowMaximized", false).toBool())
    {
        w.showMaximized();
    }
    else
    {
        w.show();
    }

    return QApplication::exec();
}
