#ifndef INPUTDIALOG_H
#define INPUTDIALOG_H

#include <QDialog>

class QLineEdit;
class QComboBox;
class QVBoxLayout;

class InputDialog : public QDialog
{
    Q_OBJECT

public:
    explicit InputDialog(const QString &title,
                         const QString &label,
                         const QString &initialText = QString(),
                         QWidget *parent = nullptr);

    // Для режима "выбор из списка"
    explicit InputDialog(const QString &title,
                         const QString &label,
                         const QStringList &items,
                         QWidget *parent = nullptr);

    QString textValue() const;
    QString selectedItem() const;

private:
    QLineEdit *m_lineEdit = nullptr;
    QComboBox *m_comboBox = nullptr;

    // Общие части обоих вариантов диалога
    void addHeader(QVBoxLayout *layout,
                   const QString &title,
                   const QString &label);
    void addButtons(QVBoxLayout *layout);
};

#endif // INPUTDIALOG_H