#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>

class QPushButton;
class QStackedWidget;
class QCheckBox;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);

signals:
    // Экспорт/импорт делает главное окно: оно знает про списки и папки
    void exportRequested();
    void importRequested();

    // Перекачать постеры в исходном качестве
    void refreshPostersRequested();

    // Переключение полноэкранного режима
    void fullscreenChanged(bool on);

private:
    QStackedWidget *m_stack = nullptr;
    QPushButton *m_btnGeneral = nullptr;
    QPushButton *m_btnPerformance = nullptr;
    QPushButton *m_btnData = nullptr;
    QPushButton *m_btnKeys = nullptr;
    QPushButton *m_btnAbout = nullptr;

    QCheckBox *m_animCheckBox = nullptr;
    QWidget   *m_fpsContainer = nullptr;

    void createGeneralPage();
    void createPerformancePage();
    void createDataPage();
    void createKeysPage();
    void createAboutPage();
    void updateMenuButtons(int index);
};

#endif // SETTINGSDIALOG_H