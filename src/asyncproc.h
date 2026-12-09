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
    // Not a child of context: a QProcess destroyed with its parent kills the program and can
    // still emit finished/errorOccurred, which would run onDone on a half-destroyed widget.
    auto *proc = new QProcess;
    QPointer<QObject> guard(context);
    if (context) {
        QObject::connect(context, &QObject::destroyed, proc, [proc] {
            proc->disconnect(); // no callbacks into the gone context
            proc->kill();
            proc->deleteLater();
        });
    }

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
