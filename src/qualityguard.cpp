// SPDX-FileCopyrightText: 2026 Yorre Saerens
// SPDX-License-Identifier: GPL-3.0-or-later
#include "qualityguard.h"
#include "appindex.h"
#include "fileops.h"
#include "gamingpro.h"
#include "proapps3.h"
#include "gaming.h"
#include "proapps2.h"
#include "storepro.h"
#include "sysapps.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <cmath>
#include <unistd.h>

namespace QualityGuard {

// 1. Crash Auto-Recovery + Opt-In Crash Report
QByteArray serializeCrashReportJson(const CrashReport &rep)
{
    QJsonObject o;
    o["app"] = rep.appName;
    o["exitCode"] = rep.exitCode;
    o["backtrace"] = rep.backtraceSummary;
    o["timestamp"] = rep.crashedAt.toString(Qt::ISODate);
    o["optInUpload"] = rep.optInUploadAllowed;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

AppProcessSupervisor::AppProcessSupervisor(QObject *parent) : QObject(parent) {}

void AppProcessSupervisor::recordAppCrash(const QString &appName, int exitCode, const QString &stderrTail)
{
    CrashReport r;
    r.appName = appName;
    r.exitCode = exitCode;
    r.backtraceSummary = stderrTail.left(1024);
    r.crashedAt = QDateTime::currentDateTimeUtc();
    r.optInUploadAllowed = optInCrashUpload();
    m_history << r;
    emit appCrashed(r);
}

void AppProcessSupervisor::setOptInCrashUpload(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("quality/optInCrashUpload", enabled);
}

bool AppProcessSupervisor::optInCrashUpload() const
{
    return QSettings("Arento", "ArentoOS").value("quality/optInCrashUpload", false).toBool();
}

// 2. Performance & Memory Budget
double currentProcessRssMb()
{
    QFile f("/proc/self/statm");
    if (!f.open(QIODevice::ReadOnly)) return 0.0;
    const QList<QByteArray> parts = f.readAll().simplified().split(' ');
    if (parts.size() < 2) return 0.0;
    const long pages = parts[1].toLong();
    const long pageSize = sysconf(_SC_PAGESIZE);
    return (pages * double(pageSize)) / (1024.0 * 1024.0);
}

PerfBudgetResult evaluatePerfBudget(qint64 startupMs, double rssMb, qint64 maxStartupMs, double maxRssMb)
{
    PerfBudgetResult r;
    r.startupMs = startupMs;
    r.rssMb = rssMb;
    r.startupOk = (startupMs <= maxStartupMs);
    r.memoryOk = (rssMb <= maxRssMb);
    return r;
}

// 3. Visual Regression Screenshot Comparator
double computeImageDiffPercent(const QImage &baseline, const QImage &current)
{
    if (baseline.isNull() || current.isNull() || baseline.size() != current.size())
        return 100.0;
    const QImage a = baseline.convertToFormat(QImage::Format_ARGB32);
    const QImage b = current.convertToFormat(QImage::Format_ARGB32);
    qint64 diffPixels = 0;
    const qint64 total = qint64(a.width()) * a.height();
    if (total <= 0) return 0.0;
    for (int y = 0; y < a.height(); ++y) {
        const auto *la = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const auto *lb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            if (std::abs(qRed(la[x]) - qRed(lb[x])) > 2 ||
                std::abs(qGreen(la[x]) - qGreen(lb[x])) > 2 ||
                std::abs(qBlue(la[x]) - qBlue(lb[x])) > 2) {
                ++diffPixels;
            }
        }
    }
    return (100.0 * double(diffPixels)) / double(total);
}

// 4. Deterministic Multi-Parser Fuzz Entrypoint
int fuzzAllParsers(const QByteArray &rawInput)
{
    const QString text = QString::fromUtf8(rawInput);
    (void)StorePro::parseAppStreamXml(rawInput);
    (void)StorePro::parseOdrsReviewsJson(rawInput);
    (void)ProApps2::parseVCard(text);
    (void)ProApps2::parseEcbCurrencyXml(rawInput);
    bool mathOk = false;
    (void)ProApps2::ProMathParser::evaluate(text.left(64), 1.5, &mathOk);
    (void)EventViewerApp::parseJournalJsonLines(text);
    (void)FileOps::trashInfoOriginalPath(text, QStringLiteral("/tmp/Trash"));
    (void)ProApps3::parseSmartctlOutput(text);
    (void)GamingPro::parseGeProtonReleasesJson(rawInput);
    (void)AppIndex::parseDesktopActions(text);
    (void)Gaming::parseSteamManifest(text);
    return rawInput.size();
}

// 5. SPDX 2.3 SBOM Generator
QByteArray generateSpdxSbomJson(const QString &version, const QStringList &dependencies)
{
    QJsonObject doc;
    doc["spdxVersion"] = "SPDX-2.3";
    doc["dataLicense"] = "CC0-1.0";
    doc["SPDXID"] = "SPDXRef-DOCUMENT";
    doc["name"] = "Arento OS " + version;
    doc["documentNamespace"] = "https://arento-os.org/spdx/arento-os-" + version;
    QJsonArray pkgs;
    for (const QString &dep : dependencies) {
        QJsonObject p;
        p["name"] = dep;
        p["SPDXID"] = "SPDXRef-Pkg-" + QString(dep).replace(':', '-').replace('/', '-');
        p["downloadLocation"] = "NOASSERTION";
        pkgs << p;
    }
    doc["packages"] = pkgs;
    return QJsonDocument(doc).toJson(QJsonDocument::Indented);
}

} // namespace QualityGuard
