#pragma once
#include <QObject>
#include <QProcess>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>

// Non-blocking asynchronous QProcess helper with automatic QPointer lifetime guard
namespace AsyncProc {

inline void run(const QString &program,
                const QStringList &args,
                QObject *context,
                std::function<void(int exitCode, const QString &stdOut, const QString &stdErr)> onDone)
{
    auto *proc = new QProcess(context);
    QPointer<QObject> guard(context);

    QObject::connect(proc, &QProcess::errorOccurred, proc, [proc, guard, onDone](QProcess::ProcessError) {
        if (proc->state() == QProcess::NotRunning) {
            const QString err = proc->errorString();
            proc->deleteLater();
            if (guard && onDone) onDone(-1, QString(), err);
        }
    });

    QObject::connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), proc,
                     [proc, guard, onDone](int code, QProcess::ExitStatus st) {
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        if (guard && onDone)
            onDone(st == QProcess::NormalExit ? code : -1, out, err);
    });

    proc->start(program, args);
}

} // namespace AsyncProc
