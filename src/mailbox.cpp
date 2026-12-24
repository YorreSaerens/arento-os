#include "mailbox.h"
#include "uitranslate.h"
#include "asyncproc.h"
#include "asynctask.h"
#include "theme.h"
#include <QCheckBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QSslSocket>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

namespace Mail {

// ============================================================================
// Text of messages
// ============================================================================
Account guessServers(const QString &address)
{
    Account a;
    a.address = address.trimmed();
    const QString domain = a.address.section('@', 1).toLower();
    struct Known { const char *domains; const char *imap; const char *smtp; int port; };
    static const Known known[] = {
        {"gmail.com googlemail.com", "imap.gmail.com", "smtp.gmail.com", 465},
        {"outlook.com hotmail.com live.com live.be live.nl hotmail.be hotmail.nl msn.com", "outlook.office365.com", "smtp.office365.com", 587},
        {"icloud.com me.com mac.com", "imap.mail.me.com", "smtp.mail.me.com", 587},
        {"yahoo.com yahoo.fr yahoo.de ymail.com", "imap.mail.yahoo.com", "smtp.mail.yahoo.com", 465},
        {"telenet.be", "imap.telenet.be", "smtp.telenet.be", 587},
        {"proximus.be skynet.be", "imap.proximus.be", "relay.proximus.be", 587},
        {"ziggo.nl", "imap.ziggo.nl", "smtp.ziggo.nl", 587},
        {"kpnmail.nl", "imap.kpnmail.nl", "smtp.kpnmail.nl", 587},
        {"gmx.net gmx.de", "imap.gmx.net", "mail.gmx.net", 587},
    };
    for (const Known &k : known) {
        if (QString::fromLatin1(k.domains).split(' ').contains(domain)) {
            a.imapHost = QString::fromLatin1(k.imap);
            a.smtpHost = QString::fromLatin1(k.smtp);
            a.smtpPort = k.port;
            return a;
        }
    }
    if (!domain.isEmpty()) {
        a.imapHost = "imap." + domain;
        a.smtpHost = "smtp." + domain;
    }
    return a;
}

static QString decodeText(const QByteArray &bytes, const QByteArray &charset)
{
    if (!charset.isEmpty()) {
        QStringDecoder decoder(charset.constData());
        if (decoder.isValid())
            return decoder.decode(bytes);
    }
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString text = utf8.decode(bytes);
    return utf8.hasError() ? QString::fromLatin1(bytes) : text;
}

static QByteArray decodeQuotedPrintable(const QByteArray &in, bool header)
{
    QByteArray out;
    out.reserve(in.size());
    for (qsizetype i = 0; i < in.size(); ++i) {
        const char c = in.at(i);
        if (c == '=' && i + 1 < in.size() && (in.at(i + 1) == '\r' || in.at(i + 1) == '\n')) {
            i += (in.at(i + 1) == '\r' && i + 2 < in.size() && in.at(i + 2) == '\n') ? 2 : 1; // soft line break
        } else if (c == '=' && i + 2 < in.size() && isxdigit(uchar(in.at(i + 1))) && isxdigit(uchar(in.at(i + 2)))) {
            out += QByteArray::fromHex(in.mid(i + 1, 2));
            i += 2;
        } else {
            out += header && c == '_' ? ' ' : c;
        }
    }
    return out;
}

QString decodeHeader(const QByteArray &value)
{
    static const QRegularExpression word("=\\?([^?*]+)(?:\\*[^?]*)?\\?([bBqQ])\\?([^?]*)\\?=");
    const QString in = decodeText(value, {});
    QString out;
    qsizetype at = 0;
    bool previousWord = false;
    auto it = word.globalMatch(in);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString between = in.mid(at, m.capturedStart() - at);
        if (!previousWord || !between.trimmed().isEmpty())
            out += between; // white space between two encoded words does not count
        const QByteArray data = m.captured(3).toLatin1();
        const bool base64 = m.captured(2).compare("b", Qt::CaseInsensitive) == 0;
        out += decodeText(base64 ? QByteArray::fromBase64(data) : decodeQuotedPrintable(data, true), m.captured(1).toLatin1());
        at = m.capturedEnd();
        previousWord = true;
    }
    return (out + in.mid(at)).simplified();
}

QByteArray encodeHeader(const QString &value)
{
    const QString line = value.simplified(); // no line breaks: they would start another header
    const QByteArray utf8 = line.toUtf8();
    bool plain = !line.contains(QLatin1String("=?"));
    for (const char c : utf8)
        plain = plain && uchar(c) < 128;
    if (plain)
        return utf8;
    QByteArray out, chunk;
    const auto flush = [&out, &chunk] {
        if (chunk.isEmpty())
            return;
        if (!out.isEmpty())
            out += "\r\n ";
        out += "=?utf-8?b?" + chunk.toBase64() + "?=";
        chunk.clear();
    };
    for (const uint c : line.toUcs4()) { // a word holds at most 75 characters and whole letters
        const char32_t ch = c;
        const QByteArray one = QString::fromUcs4(&ch, 1).toUtf8();
        if (chunk.size() + one.size() > 42)
            flush();
        chunk += one;
    }
    flush();
    return out;
}

QString decodeFolderName(const QString &name)
{
    QString out;
    for (qsizetype i = 0; i < name.size(); ++i) {
        const qsizetype end = name.at(i) == '&' ? name.indexOf('-', i) : -1;
        if (end < 0) {
            out += name.at(i);
            continue;
        }
        if (end == i + 1) {
            out += '&';
        } else {
            QByteArray b64 = name.mid(i + 1, end - i - 1).toLatin1();
            b64.replace(',', '/');
            const QByteArray raw = QByteArray::fromBase64(b64);
            QStringDecoder utf16(QStringDecoder::Utf16BE);
            out += utf16.decode(raw);
        }
        i = end;
    }
    return out;
}

namespace {
struct Part {
    QHash<QByteArray, QByteArray> headers; // lower case name -> value on one line
    QByteArray body;
};

Part splitPart(const QByteArray &raw)
{
    Part part;
    qsizetype at = 0;
    QByteArray name;
    while (at < raw.size()) {
        qsizetype end = raw.indexOf('\n', at);
        if (end < 0)
            end = raw.size();
        QByteArray line = raw.mid(at, end - at);
        at = end + 1;
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.isEmpty())
            break;
        if ((line.startsWith(' ') || line.startsWith('\t')) && !name.isEmpty()) {
            part.headers[name] += ' ' + line.trimmed();
            continue;
        }
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        name = line.left(colon).trimmed().toLower();
        if (!part.headers.contains(name))
            part.headers.insert(name, line.mid(colon + 1).trimmed());
        else
            name.clear(); // a second From: does not replace the first
    }
    part.body = raw.mid(at);
    return part;
}

QByteArray parameter(const QByteArray &header, const QByteArray &name)
{
    const QRegularExpression re(";\\s*" + QRegularExpression::escape(QString::fromLatin1(name)) + "\\*?=(\"([^\"]*)\"|[^;\\s]+)",
                                QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(QString::fromUtf8(header));
    if (!m.hasMatch())
        return {};
    return (m.captured(1).startsWith('"') ? m.captured(2) : m.captured(1)).toUtf8();
}

QString fileNameOf(const Part &part)
{
    for (const auto &[header, name] : {std::pair<QByteArray, QByteArray>{"content-disposition", "filename"}, {"content-type", "name"}}) {
        QByteArray value = parameter(part.headers.value(header), name);
        if (value.isEmpty())
            continue;
        if (value.contains("''")) // filename*=utf-8''na%C3%AFef.pdf
            value = QByteArray::fromPercentEncoding(value.mid(value.indexOf("''") + 2));
        // The sender chose this name: never a path
        return decodeHeader(value).section('/', -1).section('\\', -1).remove(QRegularExpression("[\\x00-\\x1f]"));
    }
    return {};
}

void collect(const Part &part, Message &out, int depth)
{
    const QByteArray type = part.headers.value("content-type", "text/plain");
    const QByteArray kind = type.split(';').first().trimmed().toLower();
    if (kind.startsWith("multipart/") && depth < 8) {
        const QByteArray boundary = "--" + parameter(type, "boundary");
        if (boundary.size() <= 2)
            return;
        QList<QByteArray> parts;
        qsizetype start = -1;
        for (qsizetype at = 0; at < part.body.size();) {
            qsizetype end = part.body.indexOf('\n', at);
            if (end < 0)
                end = part.body.size();
            if (QByteArrayView(part.body).sliced(at, end - at).startsWith(boundary)) {
                if (start >= 0)
                    parts << part.body.mid(start, at - start);
                start = end + 1;
                if (part.body.mid(at + boundary.size(), 2) == "--")
                    break;
            }
            at = end + 1;
            if (at >= part.body.size() && start >= 0 && start < part.body.size())
                parts << part.body.mid(start); // the end of the message is missing
        }
        for (const QByteArray &p : std::as_const(parts))
            collect(splitPart(p), out, depth + 1);
        return;
    }
    const QByteArray encoding = part.headers.value("content-transfer-encoding").trimmed().toLower();
    const QByteArray data = encoding == "base64" ? QByteArray::fromBase64(part.body)
                          : encoding == "quoted-printable" ? decodeQuotedPrintable(part.body, false) : part.body;
    const QString file = fileNameOf(part);
    const bool attached = part.headers.value("content-disposition").toLower().startsWith("attachment");
    if (!attached && kind == "text/plain" && out.text.isEmpty())
        out.text = decodeText(data, parameter(type, "charset"));
    else if (!attached && kind == "text/html" && out.html.isEmpty())
        out.html = decodeText(data, parameter(type, "charset"));
    else if (!file.isEmpty() || attached)
        out.attachments << Attachment{file.isEmpty() ? QStringLiteral("bijlage") : file, data};
}
} // namespace

Message parseMessage(const QByteArray &raw)
{
    const Part top = splitPart(raw);
    Message m;
    m.from = decodeHeader(top.headers.value("from"));
    m.to = decodeHeader(top.headers.value("to"));
    m.subject = decodeHeader(top.headers.value("subject"));
    m.replyTo = decodeHeader(top.headers.value("reply-to"));
    m.messageId = QString::fromUtf8(top.headers.value("message-id")).simplified();
    m.references = QString::fromUtf8(top.headers.value("references")).simplified();
    m.date = QDateTime::fromString(QString::fromUtf8(top.headers.value("date")).remove(QRegularExpression("\\s*\\(.*\\)$")), Qt::RFC2822Date);
    collect(top, m, 0);
    return m;
}

QStringList recipients(const QString &to)
{
    QStringList out;
    static const QRegularExpression address("[^\\s<>\",;]+@[^\\s<>\",;]+");
    auto it = address.globalMatch(to);
    while (it.hasNext()) {
        const QString one = it.next().captured();
        if (!out.contains(one, Qt::CaseInsensitive))
            out << one;
    }
    return out;
}

QByteArray composeMessage(const Account &account, const Message &message)
{
    const QString domain = account.address.section('@', 1).isEmpty() ? QStringLiteral("localhost") : account.address.section('@', 1);
    QString name = account.name.simplified();
    name.remove('"').remove('\\');
    QByteArray out;
    out += "From: " + (name.isEmpty() ? QByteArray() : (encodeHeader(name).startsWith("=?") ? encodeHeader(name) : '"' + name.toUtf8() + '"') + ' ')
         + '<' + account.address.simplified().toUtf8() + ">\r\n";
    QByteArrayList to;
    for (const QString &r : recipients(message.to))
        to << '<' + r.toUtf8() + '>';
    out += "To: " + to.join(",\r\n ") + "\r\n";
    out += "Subject: " + encodeHeader(message.subject) + "\r\n";
    out += "Date: " + QDateTime::currentDateTime().toString(Qt::RFC2822Date).toUtf8() + "\r\n";
    out += "Message-ID: <" + QUuid::createUuid().toByteArray(QUuid::WithoutBraces) + '@' + domain.toUtf8() + ">\r\n";
    if (!message.messageId.isEmpty()) { // the message this is an answer to
        out += "In-Reply-To: " + message.messageId.simplified().toUtf8() + "\r\n";
        out += "References: " + (message.references + ' ' + message.messageId).simplified().toUtf8().replace(' ', "\r\n ") + "\r\n";
    }
    out += "MIME-Version: 1.0\r\n";
    const auto wrapped = [](const QByteArray &data) {
        const QByteArray b64 = data.toBase64();
        QByteArray lines;
        for (qsizetype i = 0; i < b64.size(); i += 76)
            lines += b64.mid(i, 76) + "\r\n";
        return lines;
    };
    const QByteArray text = "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n" + wrapped(message.text.toUtf8());
    if (message.attachments.isEmpty())
        return out + text;
    const QByteArray boundary = "arento-" + QUuid::createUuid().toByteArray(QUuid::Id128);
    out += "Content-Type: multipart/mixed; boundary=\"" + boundary + "\"\r\n\r\n--" + boundary + "\r\n" + text;
    for (const Attachment &a : message.attachments) {
        out += "--" + boundary + "\r\nContent-Type: " + QMimeDatabase().mimeTypeForFileNameAndData(a.name, a.data).name().toUtf8()
             + "\r\nContent-Transfer-Encoding: base64\r\nContent-Disposition: attachment; filename*=utf-8''"
             + QUrl::toPercentEncoding(a.name) + "\r\n\r\n" + wrapped(a.data);
    }
    return out + "--" + boundary + "--\r\n";
}

static QString plainText(const Message &message)
{
    if (!message.text.isEmpty() || message.html.isEmpty())
        return message.text;
    QTextDocument doc;
    doc.setHtml(message.html);
    return doc.toPlainText();
}

QString quoteForReply(const Message &message)
{
    QString text = plainText(message);
    text.replace("\r\n", "\n");
    QString out = QString("\n\nOp %1 schreef %2:\n").arg(QLocale().toString(message.date.toLocalTime(), "d MMMM yyyy HH:mm"), message.from);
    for (const QString &line : text.trimmed().split('\n'))
        out += (line.startsWith('>') ? ">" : "> ") + line + '\n';
    return out;
}

// ============================================================================
// Connections
// ============================================================================
namespace {
constexpr int kWaitMs = 20000;
constexpr qsizetype kLargest = 60 * 1024 * 1024;

QString connectionError(const QSslSocket &s, const QString &host)
{
    switch (s.error()) {
    case QAbstractSocket::HostNotFoundError: return QString("De mailserver %1 bestaat niet of je bent niet verbonden met internet.").arg(host);
    case QAbstractSocket::ConnectionRefusedError: return QString("%1 weigert de verbinding. Controleer de poort.").arg(host);
    case QAbstractSocket::SslHandshakeFailedError: return QString("Geen veilige verbinding met %1: %2").arg(host, s.errorString());
    case QAbstractSocket::SocketTimeoutError: return QString("%1 antwoordt niet.").arg(host);
    default: return QString("Verbinden met %1 is niet gelukt: %2").arg(host, s.errorString());
    }
}

struct Reply {
    bool ok = false;
    QByteArray status; // text after OK / NO / BAD
    struct Line { QByteArray text; QByteArrayList literals; };
    QList<Line> lines;
};

class Imap
{
public:
    QString open(const Account &a)
    {
        m_socket.connectToHostEncrypted(a.imapHost, quint16(a.imapPort));
        if (!m_socket.waitForEncrypted(kWaitMs))
            return connectionError(m_socket, a.imapHost);
        QByteArray hello;
        if (!readLine(hello) || !hello.startsWith("* OK"))
            return QString("%1 is geen mailserver voor ontvangen berichten (IMAP).").arg(a.imapHost);
        const QString user = a.user.isEmpty() ? a.address : a.user;
        const QByteArray token = (QByteArray(1, '\0') + user.toUtf8() + '\0' + a.password.toUtf8()).toBase64();
        const QByteArray tag = nextTag();
        m_socket.write(tag + " AUTHENTICATE PLAIN\r\n");
        QByteArray line;
        while (readLine(line) && line.startsWith("* ")) { }
        if (line.startsWith('+')) {
            m_socket.write(token + "\r\n");
            while (readLine(line) && line.startsWith("* ")) { }
        } else if (line.startsWith(tag)) { // an older server
            const Reply r = command("LOGIN " + quoted(user.toUtf8()) + ' ' + quoted(a.password.toUtf8()));
            line = tag + (r.ok ? " OK" : " NO " + r.status);
        }
        if (line.startsWith(tag + " OK"))
            return {};
        return QStringLiteral("Aanmelden is niet gelukt. Controleer je adres en wachtwoord. Sommige aanbieders, zoals Gmail, "
                              "iCloud en Yahoo, vragen een app-wachtwoord dat je op hun website maakt.");
    }

    ~Imap()
    {
        if (m_socket.state() == QAbstractSocket::ConnectedState) {
            m_socket.write(nextTag() + " LOGOUT\r\n");
            m_socket.waitForBytesWritten(1000);
        }
    }

    static QByteArray quoted(QByteArray text)
    {
        text.replace('\r', "").replace('\n', "").replace('\\', "\\\\").replace('"', "\\\"");
        return '"' + text + '"';
    }

    Reply command(const QByteArray &text, const QByteArray &literal = {})
    {
        const QByteArray tag = nextTag();
        m_socket.write(tag + ' ' + text + "\r\n");
        Reply reply;
        Reply::Line current;
        QByteArray line;
        while (readLine(line)) {
            if (line.startsWith('+') && !literal.isEmpty()) {
                m_socket.write(literal + "\r\n");
                continue;
            }
            if (current.text.isEmpty() && line.startsWith(tag + ' ')) {
                const QByteArray rest = line.mid(tag.size() + 1);
                reply.ok = rest.startsWith("OK");
                reply.status = rest.mid(rest.indexOf(' ') + 1);
                return reply;
            }
            current.text += line;
            const qsizetype brace = line.endsWith('}') ? line.lastIndexOf('{') : -1;
            bool number = false;
            const qlonglong size = brace >= 0 ? line.mid(brace + 1, line.size() - brace - 2).toLongLong(&number) : 0;
            if (number) {
                QByteArray data;
                if (size > kLargest || !readBytes(data, size))
                    break;
                current.literals << data;
                continue;
            }
            reply.lines << current;
            current = {};
        }
        reply.status = "de verbinding is verbroken";
        m_socket.abort();
        return reply;
    }

private:
    QByteArray nextTag() { return "a" + QByteArray::number(++m_tag); }

    bool readLine(QByteArray &line)
    {
        while (!m_socket.canReadLine()) {
            if (m_socket.bytesAvailable() > 1024 * 1024 || !m_socket.waitForReadyRead(kWaitMs))
                return false;
        }
        line = m_socket.readLine();
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        return true;
    }

    bool readBytes(QByteArray &data, qsizetype size)
    {
        while (data.size() < size) {
            if (m_socket.bytesAvailable() == 0 && !m_socket.waitForReadyRead(kWaitMs))
                return false;
            data += m_socket.read(size - data.size());
        }
        return true;
    }

    QSslSocket m_socket;
    int m_tag = 0;
};
} // namespace

Result<QList<Folder>> folders(const Account &account)
{
    Imap imap;
    Result<QList<Folder>> out;
    out.error = imap.open(account);
    if (!out.error.isEmpty())
        return out;
    const Reply reply = imap.command("LIST \"\" \"*\"");
    static const QRegularExpression re("^\\* LIST \\(([^)]*)\\) (?:\"[^\"]*\"|NIL) (.+)$", QRegularExpression::CaseInsensitiveOption);
    static const QList<std::array<const char *, 3>> uses{{"\\sent", "sent", "Verzonden items"}, {"\\drafts", "drafts", "Concepten"},
        {"\\trash", "trash", "Verwijderde items"}, {"\\junk", "junk", "Ongewenste e-mail"}, {"\\archive", "archive", "Archief"}};
    for (const auto &line : reply.lines) {
        const auto m = re.match(QString::fromUtf8(line.text));
        if (!m.hasMatch() || m.captured(1).contains("\\Noselect", Qt::CaseInsensitive))
            continue;
        QString id = m.captured(2);
        if (!line.literals.isEmpty())
            id = QString::fromUtf8(line.literals.first());
        else if (id.startsWith('"'))
            id = id.mid(1, id.size() - 2).replace("\\\"", "\"").replace("\\\\", "\\");
        Folder f{id, decodeFolderName(id).replace(QRegularExpression("^INBOX[./]"), ""), {}};
        if (id.compare("INBOX", Qt::CaseInsensitive) == 0) {
            f.name = "Postvak IN";
            f.use = "inbox";
        }
        const QStringList flags = m.captured(1).toLower().split(' ');
        for (const auto &use : uses) {
            if (f.use.isEmpty() && (flags.contains(QLatin1String(use[0])) || f.name.compare(QLatin1String(use[1]), Qt::CaseInsensitive) == 0)) {
                f.use = QLatin1String(use[1]);
                f.name = QLatin1String(use[2]);
            }
        }
        out.value << f;
    }
    static const QStringList order{"inbox", "drafts", "sent", "archive", "junk", "trash", ""};
    std::stable_sort(out.value.begin(), out.value.end(), [](const Folder &a, const Folder &b) {
        return order.indexOf(a.use) < order.indexOf(b.use);
    });
    if (out.value.isEmpty())
        out.error = "De mailserver toont geen mappen.";
    return out;
}

Result<QList<Header>> headers(const Account &account, const QString &folder, int most)
{
    Imap imap;
    Result<QList<Header>> out;
    out.error = imap.open(account);
    if (!out.error.isEmpty())
        return out;
    const Reply selected = imap.command("EXAMINE " + Imap::quoted(folder.toUtf8()));
    if (!selected.ok) {
        out.error = "Deze map kan niet worden geopend: " + QString::fromUtf8(selected.status);
        return out;
    }
    int count = 0;
    static const QRegularExpression exists("^\\* (\\d+) EXISTS");
    for (const auto &line : selected.lines)
        if (const auto m = exists.match(QString::fromLatin1(line.text)); m.hasMatch())
            count = m.captured(1).toInt();
    if (count == 0)
        return out;
    const QByteArray range = QByteArray::number(qMax(1, count - most + 1)) + ":*";
    const Reply reply = imap.command("FETCH " + range + " (UID FLAGS BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT DATE)])");
    if (!reply.ok) {
        out.error = "De berichten kunnen niet worden geladen: " + QString::fromUtf8(reply.status);
        return out;
    }
    static const QRegularExpression uid("UID (\\d+)");
    for (const auto &line : reply.lines) {
        const auto m = uid.match(QString::fromLatin1(line.text));
        if (!m.hasMatch() || line.literals.isEmpty())
            continue;
        const Message head = parseMessage(line.literals.first());
        out.value.prepend(Header{m.captured(1).toUInt(), head.from, head.subject, head.date, line.text.contains("\\Seen")});
    }
    return out;
}

Result<Message> message(const Account &account, const QString &folder, quint32 uid)
{
    Imap imap;
    Result<Message> out;
    out.error = imap.open(account);
    if (!out.error.isEmpty())
        return out;
    if (!imap.command("SELECT " + Imap::quoted(folder.toUtf8())).ok) {
        out.error = "Deze map kan niet worden geopend.";
        return out;
    }
    const Reply reply = imap.command("UID FETCH " + QByteArray::number(uid) + " (UID BODY[])"); // also marks it as read
    for (const auto &line : reply.lines) {
        if (!line.literals.isEmpty()) {
            out.value = parseMessage(line.literals.first());
            return out;
        }
    }
    out.error = "Dit bericht kan niet worden geladen: " + QString::fromUtf8(reply.status);
    return out;
}

Result<bool> remove(const Account &account, const QString &folder, quint32 uid, const QString &trash)
{
    Imap imap;
    Result<bool> out;
    out.error = imap.open(account);
    if (!out.error.isEmpty())
        return out;
    const QByteArray id = QByteArray::number(uid);
    if (!imap.command("SELECT " + Imap::quoted(folder.toUtf8())).ok) {
        out.error = "Deze map kan niet worden geopend.";
        return out;
    }
    if (!trash.isEmpty() && trash != folder) {
        const QByteArray target = Imap::quoted(trash.toUtf8());
        if (imap.command("UID MOVE " + id + ' ' + target).ok) {
            out.value = true;
            return out;
        }
        if (!imap.command("UID COPY " + id + ' ' + target).ok) { // no copy in the bin: keep the message
            out.error = "Het bericht kan niet naar Verwijderde items.";
            return out;
        }
    }
    out.value = imap.command("UID STORE " + id + " +FLAGS.SILENT (\\Deleted)").ok;
    // Only this message; a server without UIDPLUS cleans up when it wants to
    imap.command("UID EXPUNGE " + id);
    if (!out.value)
        out.error = "Het bericht kan niet worden verwijderd.";
    return out;
}

Result<bool> send(const Account &account, const Message &message, const QString &sentFolder)
{
    Result<bool> out;
    const QStringList to = recipients(message.to);
    if (to.isEmpty()) {
        out.error = "Vul een geldig adres in.";
        return out;
    }
    const QByteArray data = composeMessage(account, message);
    {
        QSslSocket s;
        QByteArray last;
        // Answer code of the server; several lines "250-..." belong together
        const auto answer = [&s, &last]() -> int {
            for (;;) {
                while (!s.canReadLine()) {
                    if (s.bytesAvailable() > 65536 || !s.waitForReadyRead(kWaitMs))
                        return -1;
                }
                last = s.readLine().trimmed();
                if (last.size() < 4 || last.at(3) != '-')
                    return last.left(3).toInt();
            }
        };
        const auto say = [&s, &answer](const QByteArray &text) { s.write(text + "\r\n"); return answer(); };
        const auto refused = [&out, &last](const QString &what) { out.error = what + ' ' + QString::fromUtf8(last); return out; };
        if (account.smtpPort == 465) {
            s.connectToHostEncrypted(account.smtpHost, 465);
            if (!s.waitForEncrypted(kWaitMs)) { out.error = connectionError(s, account.smtpHost); return out; }
        } else {
            s.connectToHost(account.smtpHost, quint16(account.smtpPort));
            if (!s.waitForConnected(kWaitMs)) { out.error = connectionError(s, account.smtpHost); return out; }
        }
        if (answer() != 220)
            return refused("De server voor verzenden antwoordt niet goed.");
        if (say("EHLO localhost") != 250)
            return refused("De server voor verzenden weigert de verbinding.");
        if (!s.isEncrypted()) {
            if (say("STARTTLS") != 220) // never a password over an open line
                return refused("De server voor verzenden biedt geen veilige verbinding.");
            s.startClientEncryption();
            if (!s.waitForEncrypted(kWaitMs)) { out.error = connectionError(s, account.smtpHost); return out; }
            if (say("EHLO localhost") != 250)
                return refused("De server voor verzenden weigert de verbinding.");
        }
        const QString user = account.user.isEmpty() ? account.address : account.user;
        if (say("AUTH PLAIN " + (QByteArray(1, '\0') + user.toUtf8() + '\0' + account.password.toUtf8()).toBase64()) != 235)
            return refused("Aanmelden bij de server voor verzenden is niet gelukt.");
        if (say("MAIL FROM:<" + account.address.simplified().toUtf8() + '>') != 250)
            return refused("De server weigert je adres als afzender.");
        for (const QString &r : to)
            if (const int code = say("RCPT TO:<" + r.toUtf8() + '>'); code != 250 && code != 251)
                return refused(QString("De server weigert het adres %1.").arg(r));
        if (say("DATA") != 354)
            return refused("De server weigert het bericht.");
        QByteArray body = data;
        body.replace("\r\n.", "\r\n.."); // a line with only a dot ends the message
        s.write(body + ".\r\n");
        if (answer() != 250)
            return refused("De server weigert het bericht.");
        say("QUIT");
    }
    out.value = true;
    // Gmail and Outlook keep a copy themselves
    static const QStringList keepsCopy{"smtp.gmail.com", "smtp.office365.com"};
    if (!sentFolder.isEmpty() && !keepsCopy.contains(account.smtpHost)) {
        Imap imap;
        if (imap.open(account).isEmpty())
            imap.command("APPEND " + Imap::quoted(sentFolder.toUtf8()) + " (\\Seen) {" + QByteArray::number(data.size()) + '}', data);
    }
    return out;
}

} // namespace Mail

// ============================================================================
// Window
// ============================================================================
namespace {
// Pictures in a message are not loaded: they tell the sender that you opened it, and a message
// must never show a file of this computer.
class MessageView : public QTextBrowser
{
public:
    using QTextBrowser::QTextBrowser;
    QVariant loadResource(int, const QUrl &) override { return {}; }
};

QString shownName(const QString &from)
{
    const QString name = from.section('<', 0, 0).trimmed().remove('"');
    return name.isEmpty() ? QString(from).remove('<').remove('>') : name;
}

QStringList secretKey(const QString &address) { return {"arento-mail", address}; }
} // namespace

MailApp::MailApp(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("Mail");
    resize(1080, 700);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    m_pages = new QStackedWidget(this);
    m_status = new QLabel(this);
    m_status->setObjectName("mailStatus");
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText); // servers write part of this
    m_pages->addWidget(buildSetup());
    m_pages->addWidget(buildMailbox());
    m_pages->addWidget(buildCompose());
    vl->addWidget(m_pages, 1);
    vl->addWidget(m_status);
    setDarkTheme(false);

    QSettings cfg("Arento", "ArentoOS");
    const QString address = cfg.value("mail/address").toString();
    if (address.isEmpty())
        return;
    Mail::Account a;
    a.address = address;
    a.name = cfg.value("mail/name").toString();
    a.user = cfg.value("mail/user").toString();
    a.imapHost = cfg.value("mail/imapHost").toString();
    a.imapPort = cfg.value("mail/imapPort", 993).toInt();
    a.smtpHost = cfg.value("mail/smtpHost").toString();
    a.smtpPort = cfg.value("mail/smtpPort", 587).toInt();
    m_name->setText(a.name);
    m_address->setText(a.address);
    m_user->setText(a.user);
    m_imap->setText(a.imapHost);
    m_imapPort->setValue(a.imapPort);
    m_smtp->setText(a.smtpHost);
    m_smtpPort->setValue(a.smtpPort);
    setBusy("Aanmelden bij " + address + "...");
    AsyncProc::run("secret-tool", QStringList{"lookup"} + secretKey(address), this, [this, a](int code, const QString &out, const QString &) mutable {
        if (code != 0 || out.isEmpty()) {
            m_status->setText("Vul je wachtwoord in om verder te gaan.");
            m_password->setFocus();
            return;
        }
        a.password = out;
        connectAccount(a, false);
    }, 15000);
}

QWidget *MailApp::buildSetup()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->addStretch(1);
    auto *card = new QWidget(page);
    card->setObjectName("mailCard");
    card->setMaximumWidth(520);
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(28, 24, 28, 24);
    cl->setSpacing(12);
    auto *title = new QLabel("E-mailaccount toevoegen", card);
    title->setObjectName("mailTitle");
    auto *hint = new QLabel("Werkt met elke aanbieder die IMAP aanbiedt. Voor Gmail, iCloud en Yahoo maak je eerst een app-wachtwoord "
                            "op hun website. Outlook.com en Hotmail laten dit niet meer toe: gebruik daarvoor Thunderbird uit de Arento Store.", card);
    hint->setWordWrap(true);
    hint->setObjectName("mailMuted");
    cl->addWidget(title);
    cl->addWidget(hint);
    auto *form = new QFormLayout;
    form->setSpacing(10);
    m_name = new QLineEdit(card);
    m_address = new QLineEdit(card);
    m_address->setPlaceholderText("naam@voorbeeld.be");
    m_password = new QLineEdit(card);
    m_password->setEchoMode(QLineEdit::Password);
    form->addRow("Je naam", m_name);
    form->addRow("E-mailadres", m_address);
    form->addRow("Wachtwoord", m_password);
    cl->addLayout(form);
    auto *more = new QCheckBox("Serverinstellingen tonen", card);
    cl->addWidget(more);
    auto *servers = new QWidget(card);
    auto *sf = new QFormLayout(servers);
    sf->setContentsMargins(0, 0, 0, 0);
    sf->setSpacing(10);
    m_user = new QLineEdit(servers);
    m_user->setPlaceholderText("Alleen als die anders is dan je e-mailadres");
    m_imap = new QLineEdit(servers);
    m_imapPort = new QSpinBox(servers);
    m_smtp = new QLineEdit(servers);
    m_smtpPort = new QSpinBox(servers);
    for (QSpinBox *box : {m_imapPort, m_smtpPort})
        box->setRange(1, 65535);
    m_imapPort->setValue(993);
    m_smtpPort->setValue(587);
    m_imapPort->setAccessibleName("Poort voor ontvangen");
    m_smtpPort->setAccessibleName("Poort voor verzenden");
    const auto withPort = [servers](QLineEdit *host, QSpinBox *port) {
        auto *row = new QHBoxLayout;
        row->addWidget(host, 1);
        row->addWidget(port);
        Q_UNUSED(servers);
        return row;
    };
    sf->addRow("Gebruikersnaam", m_user);
    sf->addRow("Ontvangen (IMAP)", withPort(m_imap, m_imapPort));
    sf->addRow("Verzenden (SMTP)", withPort(m_smtp, m_smtpPort));
    servers->hide();
    cl->addWidget(servers);
    connect(more, &QCheckBox::toggled, servers, &QWidget::setVisible);
    m_connectBtn = new QPushButton("Aanmelden", card);
    m_connectBtn->setObjectName("primaryBtn");
    cl->addWidget(m_connectBtn, 0, Qt::AlignRight);
    auto *row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(card, 1);
    row->addStretch();
    outer->addLayout(row);
    outer->addStretch(2);
    connect(m_address, &QLineEdit::textEdited, this, [this](const QString &text) {
        const Mail::Account a = Mail::guessServers(text);
        m_imap->setText(a.imapHost);
        m_smtp->setText(a.smtpHost);
        m_smtpPort->setValue(a.smtpPort);
    });
    const auto go = [this] {
        Mail::Account a;
        a.name = m_name->text().trimmed();
        a.address = m_address->text().trimmed();
        a.user = m_user->text().trimmed();
        a.password = m_password->text();
        a.imapHost = m_imap->text().trimmed();
        a.imapPort = m_imapPort->value();
        a.smtpHost = m_smtp->text().trimmed();
        a.smtpPort = m_smtpPort->value();
        if (Mail::recipients(a.address).value(0) != a.address || a.password.isEmpty()) {
            m_status->setText("Vul je e-mailadres en wachtwoord in.");
            return;
        }
        connectAccount(a, true);
    };
    connect(m_connectBtn, &QPushButton::clicked, this, go);
    connect(m_password, &QLineEdit::returnPressed, this, go);
    return page;
}

QWidget *MailApp::buildMailbox()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *bar = new QWidget(page);
    bar->setObjectName("mailBar");
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(12, 8, 12, 8);
    bl->setSpacing(8);
    auto *newBtn = new QPushButton("Nieuw bericht", bar);
    newBtn->setObjectName("primaryBtn");
    m_replyBtn = new QPushButton("Beantwoorden", bar);
    m_deleteBtn = new QPushButton("Verwijderen", bar);
    auto *refresh = new QPushButton("Vernieuwen", bar);
    auto *signOut = new QPushButton("Account verwijderen", bar);
    m_replyBtn->setEnabled(false);
    m_deleteBtn->setEnabled(false);
    bl->addWidget(newBtn);
    bl->addWidget(m_replyBtn);
    bl->addWidget(m_deleteBtn);
    bl->addWidget(refresh);
    bl->addStretch();
    bl->addWidget(signOut);
    vl->addWidget(bar);

    auto *split = new QSplitter(Qt::Horizontal, page);
    m_folders = new QListWidget(split);
    m_folders->setObjectName("mailFolders");
    m_folders->setAccessibleName("Mappen");
    m_list = new QListWidget(split);
    m_list->setObjectName("mailList");
    m_list->setAccessibleName("Berichten");
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *reader = new QWidget(split);
    auto *rl = new QVBoxLayout(reader);
    rl->setContentsMargins(20, 16, 20, 12);
    rl->setSpacing(10);
    m_head = new QLabel(reader);
    m_head->setWordWrap(true);
    m_head->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_attachRow = new QWidget(reader);
    new QHBoxLayout(m_attachRow);
    m_attachRow->layout()->setContentsMargins(0, 0, 0, 0);
    m_view = new MessageView(reader);
    m_view->setObjectName("mailView");
    m_view->setAccessibleName("Inhoud van het bericht");
    m_view->setOpenExternalLinks(true);
    m_view->setFrameShape(QFrame::NoFrame);
    rl->addWidget(m_head);
    rl->addWidget(m_attachRow);
    rl->addWidget(m_view, 1);
    split->addWidget(m_folders);
    split->addWidget(m_list);
    split->addWidget(reader);
    split->setSizes({190, 320, 570});
    split->setStretchFactor(2, 1);
    split->setChildrenCollapsible(false);
    vl->addWidget(split, 1);

    connect(newBtn, &QPushButton::clicked, this, [this] { startCompose(nullptr); });
    connect(m_replyBtn, &QPushButton::clicked, this, [this] { startCompose(&m_message); });
    connect(m_deleteBtn, &QPushButton::clicked, this, &MailApp::removeCurrent);
    connect(refresh, &QPushButton::clicked, this, [this] { loadFolder(m_folder); });
    connect(signOut, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, "Account verwijderen", QString("%1 van deze computer verwijderen? Je berichten blijven op de mailserver staan.").arg(m_account.address))
            != QMessageBox::Yes)
            return;
        AsyncProc::run("secret-tool", QStringList{"clear"} + secretKey(m_account.address), nullptr, {}, 15000);
        QSettings("Arento", "ArentoOS").remove("mail");
        ++m_job;
        m_account = {};
        m_password->clear();
        m_status->clear();
        m_pages->setCurrentIndex(0);
    });
    connect(m_folders, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_folderList.size())
            loadFolder(m_folderList.at(row).id);
    });
    connect(m_list, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_headerList.size())
            showMessage(m_headerList.at(row).uid);
    });
    return page;
}

QWidget *MailApp::buildCompose()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(20, 14, 20, 14);
    vl->setSpacing(10);
    auto *bar = new QHBoxLayout;
    m_sendBtn = new QPushButton("Verzenden", page);
    m_sendBtn->setObjectName("primaryBtn");
    auto *attach = new QPushButton("Bijlage toevoegen", page);
    auto *cancel = new QPushButton("Annuleren", page);
    m_attachLabel = new QLabel(page);
    m_attachLabel->setTextFormat(Qt::PlainText);
    bar->addWidget(m_sendBtn);
    bar->addWidget(attach);
    bar->addWidget(m_attachLabel, 1);
    bar->addWidget(cancel);
    vl->addLayout(bar);
    auto *form = new QFormLayout;
    m_to = new QLineEdit(page);
    m_subject = new QLineEdit(page);
    form->addRow("Aan", m_to);
    form->addRow("Onderwerp", m_subject);
    vl->addLayout(form);
    m_body = new QTextEdit(page);
    m_body->setAcceptRichText(false);
    m_body->setAccessibleName("Bericht");
    vl->addWidget(m_body, 1);
    connect(m_sendBtn, &QPushButton::clicked, this, &MailApp::sendMail);
    connect(cancel, &QPushButton::clicked, this, [this] {
        if (!m_body->document()->isModified()
            || QMessageBox::question(this, "Bericht weggooien", "Wil je dit bericht weggooien?") == QMessageBox::Yes)
            m_pages->setCurrentIndex(1);
    });
    connect(attach, &QPushButton::clicked, this, [this] {
        for (const QString &path : QFileDialog::getOpenFileNames(this, "Bijlage kiezen", QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))) {
            QFile f(path);
            if (f.size() > 25 * 1024 * 1024 || !f.open(QIODevice::ReadOnly)) {
                m_status->setText(QString("%1 is te groot of kan niet worden gelezen (hoogstens 25 MB).").arg(QFileInfo(path).fileName()));
                continue;
            }
            m_attach << Mail::Attachment{QFileInfo(path).fileName(), f.readAll()};
        }
        QStringList names;
        for (const auto &a : std::as_const(m_attach))
            names << a.name;
        m_attachLabel->setText(names.join(", "));
    });
    return page;
}

void MailApp::setBusy(const QString &text) { m_status->setText(text); }

QString MailApp::folderFor(const QString &use) const
{
    for (const auto &f : m_folderList)
        if (f.use == use)
            return f.id;
    return {};
}

void MailApp::connectAccount(const Mail::Account &account, bool store)
{
    const int job = ++m_job;
    m_connectBtn->setEnabled(false);
    setBusy("Aanmelden bij " + account.address + "...");
    AsyncTask::run(this, [account] { return Mail::folders(account); }, [this, account, store, job](const Mail::Result<QList<Mail::Folder>> &r) {
        if (job != m_job)
            return;
        m_connectBtn->setEnabled(true);
        if (!r.error.isEmpty()) {
            m_status->setText(r.error);
            return;
        }
        m_account = account;
        m_folderList = r.value;
        m_password->clear();
        if (store) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("mail/address", account.address);
            cfg.setValue("mail/name", account.name);
            cfg.setValue("mail/user", account.user);
            cfg.setValue("mail/imapHost", account.imapHost);
            cfg.setValue("mail/imapPort", account.imapPort);
            cfg.setValue("mail/smtpHost", account.smtpHost);
            cfg.setValue("mail/smtpPort", account.smtpPort);
            // The password goes to the key ring of the system, over stdin so no other program sees it
            AsyncProc::run("secret-tool", QStringList{"store", "--label=Arento Mail"} + secretKey(account.address), this,
                           [this](int code, const QString &, const QString &) {
                if (code != 0)
                    m_status->setText("Je wachtwoord kan niet veilig worden bewaard. Mail vraagt het de volgende keer opnieuw.");
            }, 60000, account.password.toUtf8());
        }
        {
            const QSignalBlocker block(m_folders);
            m_folders->clear();
            for (const auto &f : std::as_const(m_folderList))
                m_folders->addItem(f.name);
        }
        m_pages->setCurrentIndex(1);
        m_folders->setCurrentRow(0);
    });
}

void MailApp::loadFolder(const QString &id)
{
    const int job = ++m_job;
    m_folder = id;
    setBusy("Berichten laden...");
    AsyncTask::run(this, [account = m_account, id] { return Mail::headers(account, id); }, [this, job](const Mail::Result<QList<Mail::Header>> &r) {
        if (job != m_job)
            return;
        if (!r.error.isEmpty()) {
            m_status->setText(r.error);
            return;
        }
        m_headerList = r.value;
        m_uid = 0;
        const QSignalBlocker block(m_list);
        m_list->clear();
        const QDate today = QDate::currentDate();
        for (const auto &h : std::as_const(m_headerList)) {
            const QDateTime when = h.date.toLocalTime();
            const QString time = !when.isValid() ? QString() : when.date() == today ? when.toString("HH:mm") : QLocale().toString(when.date(), "d MMM yyyy");
            const QString subject = h.subject.isEmpty() ? QString("(geen onderwerp)") : h.subject;
            auto *item = new QListWidgetItem(QString("%1    %2\n%3").arg(shownName(h.from), time, subject), m_list);
            item->setToolTip(subject);
            QFont f = m_list->font();
            f.setBold(!h.seen);
            item->setFont(f);
            item->setSizeHint(QSize(100, 58));
        }
        m_head->clear();
        m_view->clear();
        m_replyBtn->setEnabled(false);
        m_deleteBtn->setEnabled(false);
        m_status->setText(m_headerList.isEmpty() ? QString("Deze map is leeg")
                                                 : QString("%1 berichten, bijgewerkt om %2").arg(m_headerList.size()).arg(QTime::currentTime().toString("HH:mm")));
    });
}

void MailApp::showMessage(quint32 uid)
{
    const int job = ++m_job;
    m_uid = uid;
    setBusy("Bericht laden...");
    AsyncTask::run(this, [account = m_account, folder = m_folder, uid] { return Mail::message(account, folder, uid); },
                   [this, job](const Mail::Result<Mail::Message> &r) {
        if (job != m_job)
            return;
        m_status->setText(r.error);
        if (!r.error.isEmpty())
            return;
        m_message = r.value;
        if (QListWidgetItem *item = m_list->currentItem())
            item->setFont(m_list->font());
        m_head->setText(QString("<span style='font-size:18px;font-weight:600;'>%1</span><br>%2<br>Aan: %3 &nbsp; %4")
            .arg(m_message.subject.toHtmlEscaped(), m_message.from.toHtmlEscaped(), m_message.to.toHtmlEscaped(),
                 UiTranslate::locale().toString(m_message.date.toLocalTime(), "dddd d MMMM yyyy HH:mm")));
        if (m_message.html.isEmpty())
            m_view->setPlainText(m_message.text);
        else
            m_view->setHtml(m_message.html);
        auto *row = static_cast<QHBoxLayout *>(m_attachRow->layout());
        while (QLayoutItem *it = row->takeAt(0)) {
            if (it->widget())
                it->widget()->deleteLater();
            delete it;
        }
        for (const Mail::Attachment &a : std::as_const(m_message.attachments)) {
            auto *btn = new QPushButton(QString("%1 (%2)").arg(QString(a.name).replace('&', "&&"), QLocale().formattedDataSize(a.data.size(), 0, QLocale::DataSizeTraditionalFormat)), m_attachRow);
            btn->setToolTip("Opslaan");
            connect(btn, &QPushButton::clicked, this, [this, a] {
                const QString path = QFileDialog::getSaveFileName(this, "Bijlage opslaan", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + '/' + a.name);
                if (path.isEmpty())
                    return;
                QFile f(path);
                m_status->setText(f.open(QIODevice::WriteOnly) && f.write(a.data) == a.data.size() ? "Opgeslagen: " + path
                                                                                                    : QString("De bijlage kan niet worden opgeslagen."));
            });
            row->addWidget(btn);
        }
        row->addStretch();
        m_attachRow->setVisible(!m_message.attachments.isEmpty());
        m_replyBtn->setEnabled(true);
        m_deleteBtn->setEnabled(true);
    });
}

void MailApp::startCompose(const Mail::Message *replyTo)
{
    m_attach.clear();
    m_attachLabel->clear();
    m_replyId = replyTo ? replyTo->messageId : QString();
    m_replyRefs = replyTo ? replyTo->references : QString();
    m_to->setText(!replyTo ? QString() : replyTo->replyTo.isEmpty() ? replyTo->from : replyTo->replyTo);
    m_subject->setText(!replyTo ? QString() : replyTo->subject.startsWith("RE:", Qt::CaseInsensitive) ? replyTo->subject : "RE: " + replyTo->subject);
    m_body->setPlainText(replyTo ? Mail::quoteForReply(*replyTo) : QString());
    m_body->document()->setModified(false);
    m_status->clear();
    m_sendBtn->setEnabled(true);
    m_pages->setCurrentIndex(2);
    (replyTo ? static_cast<QWidget *>(m_body) : m_to)->setFocus();
}

void MailApp::sendMail()
{
    Mail::Message m;
    m.to = m_to->text();
    m.subject = m_subject->text();
    m.text = m_body->toPlainText();
    m.attachments = m_attach;
    m.messageId = m_replyId;
    m.references = m_replyRefs;
    if (Mail::recipients(m.to).isEmpty()) {
        m_status->setText("Vul een geldig adres in bij Aan.");
        return;
    }
    m_sendBtn->setEnabled(false);
    setBusy("Verzenden...");
    AsyncTask::run(this, [account = m_account, m, sent = folderFor("sent")] { return Mail::send(account, m, sent); }, [this](const Mail::Result<bool> &r) {
        m_sendBtn->setEnabled(true);
        if (!r.error.isEmpty()) { // the text stays in the window
            m_status->setText(r.error);
            return;
        }
        m_body->document()->setModified(false);
        m_pages->setCurrentIndex(1);
        m_status->setText("Verzonden");
    });
}

void MailApp::removeCurrent()
{
    if (m_uid == 0)
        return;
    const QString trash = folderFor("trash");
    if ((trash.isEmpty() || trash == m_folder)
        && QMessageBox::question(this, "Definitief verwijderen", "Dit bericht wordt definitief verwijderd. Doorgaan?") != QMessageBox::Yes)
        return;
    m_deleteBtn->setEnabled(false);
    setBusy("Verwijderen...");
    AsyncTask::run(this, [account = m_account, folder = m_folder, uid = m_uid, trash] { return Mail::remove(account, folder, uid, trash); },
                   [this, folder = m_folder](const Mail::Result<bool> &r) {
        if (!r.error.isEmpty()) {
            m_status->setText(r.error);
            m_deleteBtn->setEnabled(true);
        } else if (folder == m_folder) {
            loadFolder(folder);
        }
    });
}

void MailApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    const auto t = ArentoTheme::tokens(dark);
    const QString line = dark ? "#333333" : "#e0e0e0", pane = dark ? "#202020" : "#f3f3f3", view = dark ? "#1b1b1b" : "#ffffff",
                  fg = t.textPrimary.name(), sub = dark ? "#cfcfcf" : "#5f5f5f", control = dark ? "#2d2d2d" : "#fbfbfb",
                  hover = dark ? "rgba(255,255,255,20)" : "rgba(0,0,0,12)", onAccent = t.accent.lightness() > 150 ? "#000000" : "#ffffff";
    setStyleSheet(QString(
        "MailApp, QStackedWidget { background: %1; } QWidget { color: %2; font-size: 14px; }"
        "QWidget#mailBar { background: %1; border-bottom: 1px solid %3; }"
        "QWidget#mailCard { background: %4; border: 1px solid %3; border-radius: 8px; }"
        "QLabel { background: transparent; } QLabel#mailTitle { font-size: 20px; font-weight: 600; } QLabel#mailMuted { color: %5; font-size: 13px; }"
        "QLabel#mailStatus { color: %5; font-size: 12px; padding: 6px 14px; border-top: 1px solid %3; }"
        "QListWidget { background: %1; border: none; border-right: 1px solid %3; padding: 6px; outline: none; }"
        "QListWidget#mailList { background: %4; }"
        "QListWidget::item { border-radius: 4px; padding: 8px 10px; color: %2; }"
        "QListWidget::item:hover { background: %6; } QListWidget::item:selected { background: %6; color: %2; border-left: 3px solid %7; }"
        "QTextBrowser#mailView { background: %4; border: none; }")
        .arg(pane, fg, line, view, sub, hover, t.accent.name())
        + QString(
        "QLineEdit, QSpinBox, QTextEdit { background: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 6px 8px; }"
        "QLineEdit:focus, QTextEdit:focus { border-bottom: 2px solid %4; }"
        "QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 6px 14px; }"
        "QPushButton:hover { background: %5; } QPushButton:disabled { color: #8a8a8a; }"
        "QPushButton#primaryBtn { background: %4; color: %6; border: 1px solid %4; }")
        .arg(control, fg, line, t.accent.name(), hover, onAccent));
}
