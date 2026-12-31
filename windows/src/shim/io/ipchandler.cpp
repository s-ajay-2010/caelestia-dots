#include "ipchandler.hpp"

#include <qcolor.h>
#include <qcoreapplication.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalserver.h>
#include <qlocalsocket.h>
#include <qmetaobject.h>

#include "commands.hpp"
#include "winutil.hpp"

using namespace Qt::StringLiterals;

namespace {

QList<IpcHandler*> s_handlers;

QString toText(const QVariant& value) {
    if (value.typeId() == QMetaType::QColor)
        return value.value<QColor>().name(QColor::HexArgb);
    if (value.canConvert<QString>())
        return value.toString();
    return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
}

QString signature(const QMetaMethod& method) {
    QStringList args;
    const auto names = method.parameterNames();
    for (int i = 0; i < method.parameterCount(); ++i)
        args << u"%1: %2"_s.arg(QString::fromUtf8(names.value(i)), QString::fromUtf8(method.parameterTypeName(i)));
    return u"function %1(%2): %3"_s.arg(QString::fromUtf8(method.name()), args.join(u", "_s),
        QString::fromUtf8(method.returnMetaType().name()));
}

template <typename F> void eachFunction(const IpcHandler* handler, F&& f) {
    const auto* const meta = handler->metaObject();
    for (int i = IpcHandler::staticMetaObject.methodCount(); i < meta->methodCount(); ++i) {
        const auto method = meta->method(i);
        if (method.methodType() == QMetaMethod::Slot || method.methodType() == QMetaMethod::Method)
            f(method);
    }
}

} // namespace

IpcHandler::IpcHandler(QObject* parent)
    : PostReloadHook(parent) {
    s_handlers << this;
}

IpcHandler::~IpcHandler() {
    s_handlers.removeOne(this);
}

void IpcHandler::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

void IpcHandler::setTarget(const QString& target) {
    if (target == m_target)
        return;
    m_target = target;
    emit targetChanged();
}

IpcHandler::Reply IpcHandler::call(const QString& target, const QString& function, const QStringList& args) {
    bool known = false;
    for (auto* const handler : std::as_const(s_handlers)) {
        if (!handler->m_enabled || handler->m_target != target)
            continue;
        known = true;
        QMetaMethod found;
        eachFunction(handler, [&](const QMetaMethod& method) {
            if (method.name() == function.toUtf8())
                found = method;
        });
        if (!found.isValid())
            continue;
        if (found.parameterCount() != args.size()) {
            return { false,
                u"Expected %1 arguments, got %2: %3"_s.arg(found.parameterCount()).arg(args.size()).arg(signature(found)) };
        }

        QList<QVariant> values;
        for (int i = 0; i < args.size(); ++i) {
            const auto type = found.parameterMetaType(i);
            QVariant value(args[i]);
            if (type.id() != QMetaType::QVariant && !value.convert(type))
                return { false, u"\"%1\" is not a valid %2"_s.arg(args[i], QString::fromUtf8(type.name())) };
            values << value;
        }
        // moc's calling convention: the return value first, then a pointer to every argument
        const auto returnType = found.returnMetaType();
        const bool returnsVariant = returnType.id() == QMetaType::QVariant;
        QVariant result = returnsVariant || returnType.id() == QMetaType::Void ? QVariant() : QVariant(returnType);
        QList<void*> data{ returnsVariant ? static_cast<void*>(&result) : result.data() };
        for (int i = 0; i < values.size(); ++i) {
            data << (found.parameterMetaType(i).id() == QMetaType::QVariant ? static_cast<void*>(&values[i])
                                                                            : values[i].data());
        }
        QMetaObject::metacall(handler, QMetaObject::InvokeMetaMethod, found.methodIndex(), data.data());
        return { true, returnType.id() == QMetaType::Void ? QString() : toText(result) };
    }
    return { false, known ? u"Target \"%1\" has no function \"%2\""_s.arg(target, function)
                          : u"There is no target \"%1\""_s.arg(target) };
}

QString IpcHandler::list() {
    QStringList lines;
    for (const auto* const handler : std::as_const(s_handlers)) {
        if (!handler->m_enabled || handler->m_target.isEmpty())
            continue;
        lines << u"target "_s + handler->m_target;
        eachFunction(handler, [&](const QMetaMethod& method) { lines << u"  "_s + signature(method); });
    }
    return lines.join(u'\n');
}

void IpcHandler::listen() {
    auto* const server = new QLocalServer(qApp);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(server, &QLocalServer::newConnection, server, [server] {
        while (auto* const socket = server->nextPendingConnection()) {
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QLocalSocket::readyRead, socket, [socket] {
                while (socket->canReadLine()) {
                    const auto request = QJsonDocument::fromJson(socket->readLine()).object();
                    Reply reply;
                    if (request.contains("list"_L1)) {
                        reply = { true, list() };
                    } else if (request.contains("quit"_L1)) {
                        reply = { true, {} };
                        QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
                    } else if (request.contains("notify"_L1)) {
                        const auto text = request.value("notify"_L1).toObject();
                        caelestia::win::runDetached({ u"notify-send"_s, u"-a"_s, u"Caelestia"_s, u"-i"_s,
                            text.value("icon"_L1).toString(), text.value("summary"_L1).toString(),
                            text.value("body"_L1).toString() });
                        reply = { true, {} };
                    } else {
                        QStringList args;
                        const auto array = request.value("args"_L1).toArray();
                        for (const auto& arg : array)
                            args << arg.toString();
                        reply = call(request.value("target"_L1).toString(), request.value("function"_L1).toString(), args);
                    }
                    const QJsonObject response{ { u"ok"_s, reply.ok }, { u"text"_s, reply.text } };
                    socket->write(QJsonDocument(response).toJson(QJsonDocument::Compact) + '\n');
                    socket->flush();
                }
            });
        }
    });
    if (!server->listen(caelestia::win::pipeName(u"caelestia-ipc"_s)))
        qWarning() << "Unable to listen for commands:" << server->errorString();
}
