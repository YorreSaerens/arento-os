#pragma once
#include <QCoreApplication>
#include <QObject>
#include <QPointer>
#include <QThreadPool>

// Runs blocking work on the global thread pool and hands the result back to the GUI thread
namespace AsyncTask {

// Call from the GUI thread. work() runs on a worker thread and must not touch widgets;
// done(result) runs on the GUI thread, unless context has been destroyed meanwhile.
template <typename Work, typename Done>
void run(QObject *context, Work work, Done done, int priority = 0)
{
    const QPointer<QObject> guard(context);
    QThreadPool::globalInstance()->start([guard, work, done]() {
        auto result = work();
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, done, result]() {
            if (guard)
                done(result);
        }, Qt::QueuedConnection);
    }, priority);
}

} // namespace AsyncTask
