// SPDX-FileCopyrightText: 2026 Yorre Saerens
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

namespace QualityGuard {

// 1. Crash Auto-Recovery + Opt-In Crash Report (for --app= child processes)
struct CrashReport {
    QString appName;
    int exitCode = 0;
    QString backtraceSummary;
    QDateTime crashedAt;
    bool optInUploadAllowed = false;
};

QByteArray serializeCrashReportJson(const CrashReport &rep);

class AppProcessSupervisor : public QObject
{
    Q_OBJECT
public:
    explicit AppProcessSupervisor(QObject *parent = nullptr);
    void recordAppCrash(const QString &appName, int exitCode, const QString &stderrTail);
    QList<CrashReport> crashHistory() const { return m_history; }
    void setOptInCrashUpload(bool enabled);
    bool optInCrashUpload() const;

signals:
    void appCrashed(const CrashReport &report);

private:
    QList<CrashReport> m_history;
};

// 2. Performance & Memory Budget Gate (< 1.5s startup, < 150 MB idle RSS)
struct PerfBudgetResult {
    qint64 startupMs = 0;
    double rssMb = 0.0;
    bool startupOk = true;
    bool memoryOk = true;
    bool passed() const { return startupOk && memoryOk; }
};

double currentProcessRssMb();
PerfBudgetResult evaluatePerfBudget(qint64 startupMs, double rssMb,
                                    qint64 maxStartupMs = 1500, double maxRssMb = 150.0);

// 3. Visual Regression Screenshot Comparator
double computeImageDiffPercent(const QImage &baseline, const QImage &current);

// 4. Deterministic Multi-Parser Fuzz Entrypoint (.desktop, .acf, NDJSON, AppStream, vCard, Math)
int fuzzAllParsers(const QByteArray &rawInput);

// 5. SPDX / SBOM Generator (CycloneDX / SPDX 2.3 JSON)
QByteArray generateSpdxSbomJson(const QString &version, const QStringList &dependencies);

} // namespace QualityGuard
