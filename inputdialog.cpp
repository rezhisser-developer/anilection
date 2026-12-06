#include "inputdialog.h"
#include "theme.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

// ============================================================
// Общие части обоих вариантов диалога
// ============================================================

void InputDialog::addHeader(QVBoxLayout *layout,
                            const QString &title,
                            const QString &label)
{
    QLabel *titleLabel = new QLabel(title, this);
    titleLabel->setStyleSheet(
        QString("color: %1; font-size: %2px; font-weight: bold;")
            .arg(Theme::Color::TextPrimary())
            .arg(Theme::Size::FontL)
        );
    layout->addWidget(titleLabel);

    if (label.isEmpty())
        return;

    QLabel *labelWidget = new QLabel(label, this);
    labelWidget->setStyleSheet(
        QString("color: %1; font-size: %2px; background: transparent;")
            .arg(Theme::Color::TextSecondary())
            .arg(Theme::Size::FontM)
        );
    layout->addWidget(labelWidget);
}

void InputDialog::addButtons(QVBoxLayout *layout)
{
    QDialogButtonBox *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
        this
        );

    buttons->button(QDialogButtonBox::Ok)->setText("Добавить");
    buttons->button(QDialogButtonBox::Cancel)->setText("Закрыть");

    connect(buttons, &QDialogButtonBox::accepted,
            this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected,
            this, &QDialog::reject);

    layout->addWidget(buttons);
}

// ============================================================
// Конструктор: поле ввода
// ============================================================

InputDialog::InputDialog(const QString &title,
                         const QString &label,
                         const QString &initialText,
                         QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    setMinimumSize(620, 170);
    resize(620, 170);

    setStyleSheet(
        Theme::dialogStyle()
        + Theme::dialogButtonStyle()
        );

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(12);

    addHeader(layout, title, label);

    m_lineEdit = new QLineEdit(this);
    m_lineEdit->setText(initialText);
    m_lineEdit->setStyleSheet(Theme::lineEditStyle());
    m_lineEdit->setMinimumHeight(36);
    layout->addWidget(m_lineEdit);

    layout->addStretch();

    addButtons(layout);

    m_lineEdit->setFocus();
    m_lineEdit->selectAll();
}

// ============================================================
// Конструктор: выпадающий список
// ============================================================

InputDialog::InputDialog(const QString &title,
                         const QString &label,
                         const QStringList &items,
                         QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    setMinimumSize(620, 190);
    resize(620, 190);

    setStyleSheet(
        Theme::dialogStyle()
        + Theme::dialogButtonStyle()
        );

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(12);

    addHeader(layout, title, label);

    m_comboBox = new QComboBox(this);
    m_comboBox->addItems(items);
    m_comboBox->setStyleSheet(
        QString(
            "QComboBox {"
            "    background-color: %1;"
            "    color: %2;"
            "    border: 1px solid %3;"
            "    border-radius: %4px;"
            "    padding: 6px 10px;"
            "    font-size: %5px;"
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
            .arg(Theme::Color::InputBg())
            .arg(Theme::Color::TextPrimary())
            .arg(Theme::Color::Border())
            .arg(Theme::Size::RadiusMedium)
            .arg(Theme::Size::FontM)
            .arg(Theme::Color::SurfaceActive())
        );
    m_comboBox->setMinimumHeight(36);
    layout->addWidget(m_comboBox);

    layout->addStretch();

    addButtons(layout);

    m_comboBox->setFocus();
}

// ============================================================
// Геттеры
// ============================================================

QString InputDialog::textValue() const
{
    return m_lineEdit ? m_lineEdit->text() : QString();
}

QString InputDialog::selectedItem() const
{
    return m_comboBox ? m_comboBox->currentText() : QString();
}
