#pragma once
#include <QWidget>
#include <QString>
#include <QList>

class QTableWidget;
class QTreeWidget;
class QComboBox;
class QLineEdit;
class QLabel;
class QTextEdit;
class QPushButton;

// Windows Event Viewer equivalent (journalctl-backed)
class EventViewerApp : public QWidget
{
    Q_OBJECT
public:
    explicit EventViewerApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct LogRecord {
        QString timestamp;
        QString level;
        QString unit;
        QString message;
    };
    static QList<LogRecord> parseJournalJsonLines(const QString &ndjson);

private:
    void refreshLogs();
    void applyFilter();
    void exportLogs();

    QComboBox *m_levelCombo = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QTableWidget *m_table = nullptr;
    QTextEdit *m_detail = nullptr;
    QLabel *m_status = nullptr;
    QList<LogRecord> m_records;
    int m_refreshGen = 0; // answers of an older refresh are ignored
    bool m_dark = false;
};

// Windows Device Manager equivalent (lspci / lsusb / lsblk / sysfs)
class DeviceManagerApp : public QWidget
{
    Q_OBJECT
public:
    explicit DeviceManagerApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void refreshDevices();
    void populateCategory(const QString &catName, const QList<QPair<QString, QString>> &items);

    QLineEdit *m_filterEdit = nullptr;
    QTreeWidget *m_tree = nullptr;
    QLabel *m_detailLbl = nullptr;
    QLabel *m_status = nullptr;
    int m_scanGen = 0; // answers of an older scan are ignored
    bool m_dark = false;
};
