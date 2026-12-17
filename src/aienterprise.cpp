#include "aienterprise.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace AiEnterprise {

// ============================================================================
// Section 16: AI, Ecosysteem & Continuïteit
// ============================================================================
QStringList recommendedOllamaModels()
{
    return {"llama3.2", "qwen2.5", "mistral", "llava", "qwen2-vl"};
}

QStringList buildOllamaPullCommand(const QString &modelName)
{
    return {"ollama", "pull", modelName};
}

QString renderAiMarkdownToHtml(const QString &markdown)
{
    // Inline markup only applies outside fenced code, where "**" and backticks are just text
    const auto inlineHtml = [](const QString &text) {
        QString html = text.toHtmlEscaped();
        static const QRegularExpression boldRe("\\*\\*(.+?)\\*\\*");
        html.replace(boldRe, "<b>\\1</b>");
        static const QRegularExpression inlineCodeRe("`([^`]+)`");
        html.replace(inlineCodeRe, "<code>\\1</code>");
        html.replace('\n', "<br>");
        return html;
    };
    // Fenced code blocks ```lang ... ```
    static const QRegularExpression codeBlockRe("```([A-Za-z0-9_+\\-]*)\\n([\\s\\S]*?)```");
    QString out;
    qsizetype pos = 0;
    auto it = codeBlockRe.globalMatch(markdown);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += inlineHtml(markdown.mid(pos, m.capturedStart() - pos));
        out += QString("<pre class='code-block' data-lang='%1'><code>%2</code></pre>")
                   .arg(m.captured(1).toHtmlEscaped(), m.captured(2).toHtmlEscaped());
        pos = m.capturedEnd();
    }
    out += inlineHtml(markdown.mid(pos));
    return out;
}

QString buildContextActionPrompt(const QString &action, const QString &selectedText)
{
    const QString a = action.toLower();
    if (a == "translate") return "Vertaal de volgende tekst natuurlijk naar het Nederlands:\n\n" + selectedText;
    if (a == "rewrite")   return "Herschrijf de volgende tekst helder en professioneel:\n\n" + selectedText;
    return "Vat de volgende tekst kort samen in kernpunten:\n\n" + selectedText;
}

QByteArray serializeHandoffPayload(const HandoffPayload &p)
{
    QJsonObject o;
    o["device"] = p.deviceName;
    o["kind"] = p.kind;
    o["data"] = p.data;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

HandoffPayload parseHandoffPayload(const QByteArray &json)
{
    HandoffPayload p;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) return p;
    const auto o = doc.object();
    p.deviceName = o["device"].toString();
    p.kind = o["kind"].toString();
    p.data = o["data"].toString();
    return p;
}

// ============================================================================
// Section 17: Zakelijk & Ontwikkelaars
// ============================================================================
QStringList buildDomainJoinCommand(const QString &domain, const QString &adminUser)
{
    return {"pkexec", "realm", "join", "--user=" + adminUser, "--", domain};
}

EnterprisePolicy parsePolicyConf(const QString &iniContent)
{
    EnterprisePolicy p;
    for (const QString &raw : iniContent.split('\n')) {
        const QString ln = raw.trimmed();
        if (ln.startsWith('#') || !ln.contains('=')) continue;
        const QString k = ln.section('=', 0, 0).trimmed();
        const QString v = ln.section('=', 1).trimmed();
        if (k == "disable_usb_storage") p.disableUsbStorage = (v == "true" || v == "1");
        else if (k == "require_luks2")  p.requireLuks2 = (v == "true" || v == "1");
        else if (k == "fixed_proxy")    p.fixedProxyUrl = v;
    }
    return p;
}

QString generateKioskSessionDesktop(const QString &appExec)
{
    QString cleanExec = appExec;
    cleanExec.remove('\r');
    cleanExec.remove('\n');
    cleanExec.remove(QChar(0));
    return QString("[Desktop Entry]\nName=Arento Kiosk (Toegewezen toegang)\nExec=%1 --kiosk\nType=Application\n")
        .arg(cleanExec);
}

QString generateRsyslogSiemForwardConfig(const QString &siemHost, int tlsPort)
{
    QString cleanHost = siemHost.trimmed();
    cleanHost.remove('"');
    cleanHost.remove('\\');
    cleanHost.remove('\r');
    cleanHost.remove('\n');
    cleanHost.remove(QChar(0));
    const int safePort = (tlsPort >= 1 && tlsPort <= 65535) ? tlsPort : 6514;
    return QString("*.* action(type=\"omfwd\" target=\"%1\" port=\"%2\" protocol=\"tcp\" StreamDriver=\"gtls\" StreamDriverMode=\"1\")\n")
        .arg(cleanHost).arg(safePort);
}

QStringList buildDistroboxCreateCommand(const QString &name, const QString &distroImage)
{
    return {"distrobox", "create", "--name", name, "--image", distroImage, "--yes"};
}

QStringList buildDistroboxExportAppCommand(const QString &containerName, const QString &appName)
{
    return {"distrobox", "enter", containerName, "--", "distrobox-export", "--app", appName};
}

QStringList buildDisposableSandboxVmCommand(const QString &baseImagePath, int ramMb)
{
    QString escapedPath = baseImagePath;
    escapedPath.replace(',', QStringLiteral(",,"));
    return {"qemu-system-x86_64", "-enable-kvm", "-m", QString::number(qMax(1024, ramMb)),
            "-snapshot", "-drive", "file=" + escapedPath + ",format=qcow2", "-display", "gtk"};
}

QStringList buildLibvirtUsbPassthroughArgs(const QString &vmName, const QString &usbXmlPath)
{
    return {"virsh", "attach-device", vmName, usbXmlPath, "--live"};
}

QByteArray exportArentoPackagesJson(const QList<InstalledPkgRecord> &pkgs)
{
    QJsonArray arr;
    for (const auto &p : pkgs) {
        QJsonObject o;
        o["id"] = p.id;
        o["source"] = p.source;
        o["version"] = p.version;
        arr << o;
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Indented);
}

QList<InstalledPkgRecord> importArentoPackagesJson(const QByteArray &json)
{
    QList<InstalledPkgRecord> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto &v : doc.array()) {
        const auto o = v.toObject();
        out << InstalledPkgRecord{o["id"].toString(), o["source"].toString(), o["version"].toString()};
    }
    return out;
}

} // namespace AiEnterprise
