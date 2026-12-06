#ifndef SCORESPINBOX_H
#define SCORESPINBOX_H

#include <QDoubleSpinBox>
#include <QLocale>
#include <QString>
#include <QValidator>

// ============================================================
// Поле личной оценки
// ============================================================
//
// Qt разбирает число только с тем разделителем, который принят
// в текущей локали (в русской — запятая). Люди же вводят и «8.5»,
// и «8,5», поэтому оба варианта приводим к локальному разделителю.

class ScoreSpinBox : public QDoubleSpinBox
{
public:
    explicit ScoreSpinBox(QWidget *parent = nullptr)
        : QDoubleSpinBox(parent) {}

    QValidator::State validate(QString &input, int &pos) const override
    {
        QString normalized = normalize(input);
        int normalizedPos = pos;

        return QDoubleSpinBox::validate(normalized, normalizedPos);
    }

    double valueFromText(const QString &text) const override
    {
        return QDoubleSpinBox::valueFromText(normalize(text));
    }

private:
    // Точка и запятая → разделитель текущей локали
    static QString normalize(const QString &text)
    {
        const QString point = QLocale().decimalPoint();

        QString result = text;
        result.replace(QLatin1Char('.'), point);
        result.replace(QLatin1Char(','), point);

        return result;
    }
};

#endif // SCORESPINBOX_H
