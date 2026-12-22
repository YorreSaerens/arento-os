#pragma once
#include <QWidget>
#include <QString>
#include <QList>

class QLineEdit;
class QLabel;
class QListWidget;
class QTableWidget;
class QTextEdit;

// 1. Full Weather App (wttr.in JSON forecast)
class WeatherApp : public QWidget
{
    Q_OBJECT
public:
    explicit WeatherApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct ForecastSummary {
        QString tempC;
        QString feelsLikeC;
        QString condition;
        QString humidity;
        QString windKmph;
        QStringList dailyLines;
        int uvIndex = -1;
        QString latitude, longitude; // of the place that was found
    };
    static ForecastSummary parseWttrJson(const QByteArray &json);

private:
    void fetchWeather();

    QLineEdit *m_cityEdit = nullptr;
    QLabel *m_bigTemp = nullptr;
    QLabel *m_details = nullptr;
    QListWidget *m_daysList = nullptr;
    QLabel *m_status = nullptr;
    bool m_dark = false;
};

// 2. Contacts App (Local Address Book + vCard .vcf Export)
class ContactsApp : public QWidget
{
    Q_OBJECT
public:
    explicit ContactsApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct Contact {
        QString name;
        QString email;
        QString phone;
        QString notes;
    };
    static QString toVCard(const Contact &c);

private:
    void loadContacts();
    void saveContacts();
    void refreshList();
    void importCards(const QString &vcards);
    void fetchCardDav();

    QLineEdit *m_search = nullptr;
    QListWidget *m_list = nullptr;
    QLineEdit *m_name = nullptr;
    QLineEdit *m_email = nullptr;
    QLineEdit *m_phone = nullptr;
    QLineEdit *m_notes = nullptr;
    QLabel *m_status = nullptr;
    QList<Contact> m_contacts;
    bool m_dark = false;
};

// 3. Maps App (OpenStreetMap / Nominatim geocoding search)
class SlippyMap;
class QComboBox;
class MapsApp : public QWidget
{
    Q_OBJECT
public:
    explicit MapsApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct GeoResult {
        QString displayName;
        QString lat;
        QString lon;
    };
    static QList<GeoResult> parseNominatimJson(const QByteArray &json);

private:
    void searchLocation();

    QLineEdit *m_query = nullptr;
    QListWidget *m_results = nullptr;
    SlippyMap *m_map = nullptr;
    QComboBox *m_travel = nullptr;
    GeoResult m_from; // start of a route
    void planRoute();
    QLabel *m_status = nullptr;
    QList<GeoResult> m_geo;
    bool m_dark = false;
};

// 4. Crash Reporter App (systemd-coredump / coredumpctl)
class CrashReporterApp : public QWidget
{
    Q_OBJECT
public:
    explicit CrashReporterApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void refreshCrashes();

    QTableWidget *m_table = nullptr;
    QTextEdit *m_detail = nullptr;
    QLabel *m_status = nullptr;
    quint64 m_detailSeq = 0;
    bool m_dark = false;
};

// 5. Mail & Calendar Hub (IMAP/SMTP/CalDAV via Thunderbird/Betterbird + Quick Compose)
class MailApp : public QWidget
{
    Q_OBJECT
public:
    explicit MailApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    QLineEdit *m_to = nullptr;
    QLineEdit *m_subject = nullptr;
    QTextEdit *m_body = nullptr;
    QLabel *m_status = nullptr;
    bool m_dark = false;
};
