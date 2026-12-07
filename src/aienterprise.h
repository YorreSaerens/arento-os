#pragma once
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace AiEnterprise {

// ============================================================================
// Section 16: AI, Ecosysteem & Continuïteit
// ============================================================================
QStringList recommendedOllamaModels(); // llama3.2, qwen2.5, mistral, llava, qwen2-vl
QStringList buildOllamaPullCommand(const QString &modelName);
QString renderAiMarkdownToHtml(const QString &markdown);
QString buildContextActionPrompt(const QString &action, const QString &selectedText); // summarize, translate, rewrite

struct HandoffPayload {
    QString deviceName;
    QString kind; // "url", "clipboard", "call_hfp", "phone_notification"
    QString data;
};

QByteArray serializeHandoffPayload(const HandoffPayload &p);
HandoffPayload parseHandoffPayload(const QByteArray &json);

// ============================================================================
// Section 17: Zakelijk & Ontwikkelaars
// ============================================================================
QStringList buildDomainJoinCommand(const QString &domain, const QString &adminUser); // realmd / SSSD / Kerberos

struct EnterprisePolicy {
    bool disableUsbStorage = false;
    bool requireLuks2 = false;
    QString fixedProxyUrl;
};

EnterprisePolicy parsePolicyConf(const QString &iniContent);
QString generateKioskSessionDesktop(const QString &appExec);
QString generateRsyslogSiemForwardConfig(const QString &siemHost, int tlsPort = 6514);
QStringList buildDistroboxCreateCommand(const QString &name, const QString &distroImage);
QStringList buildDistroboxExportAppCommand(const QString &containerName, const QString &appName);
QStringList buildDisposableSandboxVmCommand(const QString &baseImagePath, int ramMb = 4096);
QStringList buildLibvirtUsbPassthroughArgs(const QString &vmName, const QString &usbXmlPath);

// Extended arento-CLI (winget parity: Flatpak + APT + .deb + AppImage + export/import JSON)
struct InstalledPkgRecord {
    QString id;
    QString source; // "flatpak", "apt", "deb", "appimage"
    QString version;
};

QByteArray exportArentoPackagesJson(const QList<InstalledPkgRecord> &pkgs);
QList<InstalledPkgRecord> importArentoPackagesJson(const QByteArray &json);

} // namespace AiEnterprise
