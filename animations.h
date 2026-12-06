#ifndef ANIMATIONS_H
#define ANIMATIONS_H

#include <QRect>
#include <QList>
#include <QEasingCurve>
#include <functional>
#include <QDialog>

class QWidget;

// ============================================================
// Единая система анимаций приложения
// ============================================================

namespace Anim {

// ---------- Глобальный флаг ----------
bool enabled();
void setEnabled(bool on);

// ---------- Частота кадров анимаций ----------
// 60 / 170 / 250 fps: подбирается под монитор пользователя.
// Влияет на все анимации приложения, которые двигают элементы.
int  frameRate();
void setFrameRate(int fps);
int  frameInterval();   // мс между кадрами (не меньше 1)

// ---------- Длительности (мс) ----------
namespace Dur {
constexpr int Fast   = 120;   // микро-отклик
constexpr int Normal = 180;   // стандартные действия
constexpr int Slow   = 250;   // раскрытие папок
constexpr int Layout = 175;   // перестановка карточек в списке
}

// ============================================================
// Прозрачность виджета (не окна)
// ============================================================

void fadeWidget(QWidget *widget,
                qreal from,
                qreal to,
                int duration = Dur::Normal,
                std::function<void()> onFinished = nullptr,
                QEasingCurve::Type curve = QEasingCurve::OutQuart);

// Каскадное появление списка виджетов
void appearCascade(const QList<QWidget*> &widgets,
                   int delayPerItem = 25,
                   int duration = Dur::Normal);

// Каскадное исчезновение с колбэком после завершения
void disappearCascade(const QList<QWidget*> &widgets,
                      std::function<void()> onAllFinished = nullptr,
                      int delayPerItem = 15,
                      int duration = Dur::Fast);


// Появление диалога «вылетом» из-под курсора
void showDialog(QDialog *dialog, int duration = Dur::Fast);

// Плавный перенос виджета в точку с изменением прозрачности
void moveWidget(QWidget *widget,
                const QPoint &to,
                int duration,
                qreal fromOpacity,
                qreal toOpacity,
                std::function<void()> onFinished = nullptr);

// То же, но с явно заданной кривой плавности (нужно для мягкого
// «уезжания» карточек при закрытии папки)
void moveWidgetEased(QWidget *widget,
                     const QPoint &to,
                     int duration,
                     qreal fromOpacity,
                     qreal toOpacity,
                     QEasingCurve::Type easing,
                     std::function<void()> onFinished = nullptr);

// Плавный сдвиг элементов при изменении layout'а
void animateLayoutShift(QWidget *container,
                        std::function<void()> layoutChange,
                        int duration = Dur::Layout);

// Остановить идущий сдвиг «где стоим» и вернуть раскладке управление.
// Нужно перед принудительным пересчётом layout'а, иначе анимация
// доедет до устаревших целей и карточки наложатся
void stopLayoutShift(QWidget *container);

// Идёт ли сейчас анимация сдвига карточек в этом контейнере
bool layoutShiftActive(QWidget *container);

// Останавливает все анимации перемещения конкретного виджета.
// Нужно, когда анимацию прерывают: иначе «доезд» продолжит двигать
// виджет уже после того, как раскладка всё пересчитала
void stopMoves(QWidget *widget);

} // namespace Anim

#endif // ANIMATIONS_H