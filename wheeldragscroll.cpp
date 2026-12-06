#include "wheeldragscroll.h"

#include <QApplication>
#include <QCursor>
#include <QScrollArea>
#include <QScrollBar>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>

namespace
{

HHOOK g_hook = nullptr;

LRESULT CALLBACK mouseHookProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL)
    {
        const auto *info = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        const int delta = GET_WHEEL_DELTA_WPARAM(info->mouseData);

        if (delta != 0)
        {
            QWidget *widget = QApplication::widgetAt(QCursor::pos());

            while (widget && !qobject_cast<QScrollArea*>(widget))
                widget = widget->parentWidget();

            if (auto *scroll = qobject_cast<QScrollArea*>(widget))
            {
                QScrollBar *bar = scroll->verticalScrollBar();

                const int step = bar->singleStep() > 0 ? bar->singleStep() : 20;
                const int notches = delta / 120;

                bar->setValue(bar->value() - notches * step * 3);
            }
        }
    }

    return CallNextHookEx(g_hook, code, wParam, lParam);
}

} // namespace
#endif

namespace WheelDragScroll
{

void begin()
{
#ifdef Q_OS_WIN
    if (g_hook)
        return;

    g_hook = SetWindowsHookExW(WH_MOUSE_LL, mouseHookProc,
                               GetModuleHandleW(nullptr), 0);
#endif
}

void end()
{
#ifdef Q_OS_WIN
    if (!g_hook)
        return;

    UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
#endif
}

} // namespace WheelDragScroll
