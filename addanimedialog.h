#ifndef ADDANIMEDIALOG_H
#define ADDANIMEDIALOG_H

#include <QDialog>
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QPixmap>

class QLineEdit;
class QPushButton;
class QListWidget;
class QListWidgetItem;
class QNetworkReply;
class QTimer;

class AddAnimeDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AddAnimeDialog(QWidget *parent = nullptr);

signals:
    void animeSelected(int shikimoriId,
                       const QString &name,
                       const QString &russianName,
                       int episodes,
                       double score,
                       const QPixmap &poster,
                       const QString &posterUrl,
                       const QByteArray &posterData);

private slots:
    void searchAnime();
    void handleSearchReply(QNetworkReply *reply);
    void addSelectedAnime();

private:
    QLineEdit   *searchEdit    = nullptr;
    QPushButton *searchButton  = nullptr;
    QPushButton *addButton     = nullptr;
    QListWidget *resultsList   = nullptr;
    QTimer        *searchDebounce = nullptr;
    QNetworkReply *m_currentSearchReply = nullptr;
    QNetworkAccessManager *networkManager = nullptr;
};

#endif // ADDANIMEDIALOG_H