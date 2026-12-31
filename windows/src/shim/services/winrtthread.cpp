#include "winrtthread.hpp"

#include <qcoreapplication.h>
#include <qloggingcategory.h>
#include <qpointer.h>
#include <qthread.h>

#include <winrt/base.h>

Q_LOGGING_CATEGORY(lcWinrt, "caelestia.winrt", QtInfoMsg)

namespace qs::service {

void onWinrtThread(const char* what, std::function<void()> work) {
    static auto* const s_context = [] {
        auto* const thread = new QThread;
        thread->setObjectName("winrt");
        auto* const context = new QObject;
        context->moveToThread(thread);
        thread->start();
        QMetaObject::invokeMethod(context, [] { winrt::init_apartment(winrt::apartment_type::multi_threaded); });
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, thread, [thread] {
            thread->quit();
            thread->wait(1000);
        });
        return context;
    }();

    QMetaObject::invokeMethod(s_context, [what, work = std::move(work)] {
        try {
            work();
        } catch (const winrt::hresult_error& error) {
            qCWarning(lcWinrt) << what << "failed:" << QString::fromStdWString(std::wstring(error.message()))
                               << Qt::hex << static_cast<quint32>(error.code().value);
        }
    });
}

void onMainThread(QObject* context, std::function<void()> work) {
    // The QPointer is only read on the main thread, where the object lives
    QMetaObject::invokeMethod(
        qApp,
        [context = QPointer<QObject>(context), work = std::move(work)] {
            if (context)
                work();
        },
        Qt::QueuedConnection);
}

} // namespace qs::service
