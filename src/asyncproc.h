#pragma once
#include <QByteArray>
#include <QObject>
#include <QProcess>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <memory>

// Non-blocking asynchronous QProcess helper with automatic QPointer lifetime guard
namespace AsyncProc {

inline void run(const QString &program,
                const QStringList &args,
                QObject *context,
                std::function<void(int exitCode, const QString &stdOut, const QString &stdErr)> onDone,
                int timeoutMs = 0,
                const QByteArray &input = QByteArray()) // written to stdin, then closed
{
    // Not a child of context: a QProcess destroyed with its parent kills the program and can
    // still emit finished/errorOccurred, which would run onDone on a half-destroyed widget.
    auto *proc = new QProcess;
    const bool hasContext = (context != nullptr);
    QPointer<QObject> guard(context);
    // A crash or a kill can report both errorOccurred and finished: call onDone only once
    auto done = std::make_shared<bool>(false);
    if (context) {
        QObject::connect(context, &QObject::destroyed, proc, [proc] {
            proc->disconnect(); // no callbacks into the gone context
            proc->kill();
            proc->deleteLater();
        });
    }

    QObject::connect(proc, &QProcess::errorOccurred, proc, [proc, hasContext, guard, onDone, done](QProcess::ProcessError) {
        if (proc->state() == QProcess::NotRunning) {
            const QString err = proc->errorString();
            proc->deleteLater();
            if (*done) return;
            *done = true;
            if ((!hasContext || guard) && onDone) onDone(-1, QString(), err);
        }
    });

    QObject::connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), proc,
                     [proc, hasContext, guard, onDone, done](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        if (*done) return;
        *done = true;
        const QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        if ((!hasContext || guard) && onDone)
            onDone(st == QProcess::NormalExit ? code : -1, out, err);
    });

    // Deadline: kill a program that hangs, so onDone still runs (with exit code -1)
    if (timeoutMs > 0) {
        QTimer::singleShot(timeoutMs, proc, [proc] {
            if (proc->state() != QProcess::NotRunning)
                proc->kill();
        });
    }
    proc->start(program, args);
    if (!input.isEmpty() && proc->state() != QProcess::NotRunning) {
        proc->write(input);
        proc->closeWriteChannel();
    }
}

// Night light and colour filters both set the screen gamma after an async xrandr query: they share
// this counter, so only the latest choice is applied
inline int &screenGammaRequest()
{
    static int request = 0;
    return request;
}

} // namespace AsyncProc
