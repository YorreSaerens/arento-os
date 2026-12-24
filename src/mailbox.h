#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTextBrowser;
class QTextEdit;
class QToolButton;

// Mail over IMAP (reading) and SMTP (sending), always encrypted. The functions that talk to a
// server block: call them on a worker thread.
namespace Mail {

struct Account {
    QString name;
    QString address;
    QString user; // empty = the address
    QString password; // never written to the settings, see savePassword()
    QString imapHost;
    int imapPort = 993;
    QString smtpHost;
    int smtpPort = 587; // 465 = encrypted from the start, else STARTTLS
};

struct Folder {
    QString id; // the name on the server
    QString name;
    QString use; // "inbox", "sent", "trash", "junk", "drafts", "archive" or empty
};

struct Header {
    quint32 uid = 0;
    QString from;
    QString subject;
    QDateTime date;
    bool seen = false;
};

struct Attachment {
    QString name;
    QByteArray data;
};

struct Message {
    QString from;
    QString to;
    QString subject;
    QString replyTo;
    QString messageId;
    QString references;
    QDateTime date;
    QString text;
    QString html;
    QList<Attachment> attachments;
};

template <typename T>
struct Result {
    T value{};
    QString error; // empty = it worked
};

// Pure functions, see the tests
Account guessServers(const QString &address);
QString decodeHeader(const QByteArray &value);          // RFC 2047 "=?utf-8?q?...?="
QByteArray encodeHeader(const QString &value);
QString decodeFolderName(const QString &name);          // modified UTF-7 of IMAP
Message parseMessage(const QByteArray &raw);
QByteArray composeMessage(const Account &account, const Message &message);
QStringList recipients(const QString &to);              // plain addresses for SMTP
QString quoteForReply(const Message &message);

// Talk to the server
Result<QList<Folder>> folders(const Account &account);
Result<QList<Header>> headers(const Account &account, const QString &folder, int most = 100);
Result<Message> message(const Account &account, const QString &folder, quint32 uid);
Result<bool> remove(const Account &account, const QString &folder, quint32 uid, const QString &trash);
Result<bool> send(const Account &account, const Message &message, const QString &sentFolder);

} // namespace Mail

class MailApp : public QWidget
{
    Q_OBJECT
public:
    explicit MailApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    QWidget *buildSetup();
    QWidget *buildMailbox();
    QWidget *buildCompose();
    void connectAccount(const Mail::Account &account, bool store);
    void loadFolder(const QString &id);
    void showMessage(quint32 uid);
    void startCompose(const Mail::Message *replyTo);
    void sendMail();
    void removeCurrent();
    void setBusy(const QString &text);
    QString folderFor(const QString &use) const;

    Mail::Account m_account;
    QList<Mail::Folder> m_folderList;
    QList<Mail::Header> m_headerList;
    Mail::Message m_message;
    QString m_folder;
    quint32 m_uid = 0;
    int m_job = 0; // answers of an older request are ignored
    QList<Mail::Attachment> m_attach;
    QString m_replyId, m_replyRefs;

    QStackedWidget *m_pages = nullptr;
    QLabel *m_status = nullptr;
    // setup
    QLineEdit *m_name = nullptr, *m_address = nullptr, *m_password = nullptr, *m_imap = nullptr, *m_smtp = nullptr, *m_user = nullptr;
    QSpinBox *m_imapPort = nullptr, *m_smtpPort = nullptr;
    QPushButton *m_connectBtn = nullptr;
    // mailbox
    QListWidget *m_folders = nullptr;
    QListWidget *m_list = nullptr;
    QLabel *m_head = nullptr;
    QTextBrowser *m_view = nullptr;
    QWidget *m_attachRow = nullptr;
    QPushButton *m_replyBtn = nullptr, *m_deleteBtn = nullptr;
    // compose
    QLineEdit *m_to = nullptr, *m_subject = nullptr;
    QTextEdit *m_body = nullptr;
    QLabel *m_attachLabel = nullptr;
    QPushButton *m_sendBtn = nullptr;
    bool m_dark = false;
};
