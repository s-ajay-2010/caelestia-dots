#include "testing.hpp"

#include <qguiapplication.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalserver.h>
#include <qlocalsocket.h>
#include <qpointer.h>
#include <qqmlcomponent.h>
#include <qqmlcontext.h>
#include <qqmlengine.h>
#include <qquickitem.h>
#include <qquickwindow.h>
#include <qpa/qwindowsysteminterface.h>

#include "input.hpp"
#include "winutil.hpp"

using namespace Qt::StringLiterals;

namespace caelestia::win {

namespace {

class Tester : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    Q_INVOKABLE QString move(int x, int y) { return mouse({ x, y }, m_buttons, Qt::NoButton, QEvent::MouseMove); }
    Q_INVOKABLE QString press(int x, int y, int button = 1) {
        move(x, y);
        m_buttons = Qt::MouseButton(button);
        return mouse({ x, y }, m_buttons, Qt::MouseButton(button), QEvent::MouseButtonPress);
    }
    Q_INVOKABLE QString release(int x, int y, int button = 1) {
        m_buttons = Qt::NoButton;
        return mouse({ x, y }, m_buttons, Qt::MouseButton(button), QEvent::MouseButtonRelease);
    }
    Q_INVOKABLE QString click(int x, int y, int button = 1) {
        press(x, y, button);
        return release(x, y, button);
    }
    Q_INVOKABLE QString wheel(int x, int y, int steps) {
        auto* const window = at({ x, y });
        if (!window)
            return u"no window"_s;
        QWindowSystemInterface::handleWheelEvent(window, QPointF(x, y) - window->position(), QPointF(x, y), {}, { 0, steps * 120 });
        return window->title();
    }
    Q_INVOKABLE QString type(const QString& text) {
        auto* const window = target();
        if (!window)
            return u"no window"_s;
        for (const auto c : text) {
            QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyPress, c.toUpper().unicode(), Qt::NoModifier, c);
            QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyRelease, c.toUpper().unicode(), Qt::NoModifier, c);
        }
        return u"typed into "_s + window->objectName() + window->title();
    }
    Q_INVOKABLE void key(int key) {
        if (auto* const window = target()) {
            const QString text = key == Qt::Key_Return ? u"\r"_s : key == Qt::Key_Backspace ? u"\b"_s : QString();
            QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyPress, key, Qt::NoModifier, text);
            QWindowSystemInterface::handleKeyEvent(window, QEvent::KeyRelease, key, Qt::NoModifier, text);
        }
    }
    Q_INVOKABLE QString windows() const {
        QStringList lines;
        for (auto* const window : QGuiApplication::allWindows()) {
            const auto g = window->geometry();
            lines << u"%1 \"%2\" %3,%4 %5x%6 visible=%7 active=%8 mouse=%9"_s.arg(
                QString::fromUtf8(window->metaObject()->className()), window->title())
                         .arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height()).arg(window->isVisible())
                         .arg(window->isActive()).arg(MouseHook::instance()->over(window));
        }
        return lines.join(u'\n');
    }
    /// Renders one window without anything behind it
    Q_INVOKABLE bool grab(const QString& path) const {
        for (auto* const window : QGuiApplication::allWindows()) {
            auto* const quick = qobject_cast<QQuickWindow*>(window);
            if (quick && quick->isVisible() && !quick->title().isEmpty() && quick->grabWindow().save(path))
                return true;
        }
        return false;
    }
    /// The same for the overlays, as <path>0.png and so on. Shows nothing else that is on the screen
    Q_INVOKABLE int grabPanels(const QString& path) const {
        int count = 0;
        for (auto* const window : QGuiApplication::allWindows()) {
            auto* const quick = qobject_cast<QQuickWindow*>(window);
            if (quick && quick->isVisible() && quick->title().isEmpty() && quick->width() > 800 && quick->height() > 400)
                count += quick->grabWindow().save(path + QString::number(count) + u".png"_s);
        }
        return count;
    }

private:
    static QWindow* at(QPoint pos) {
        QWindow* below = nullptr;
        for (auto* const window : QGuiApplication::topLevelWindows()) {
            if (!window->isVisible() || !window->geometry().contains(pos) || !MouseHook::instance()->takes(window, pos))
                continue;
            if (!window->title().isEmpty()) // A normal window, such as the settings
                return window;
            if (!below || !(window->flags() & Qt::WindowStaysOnBottomHint))
                below = window;
        }
        return below;
    }

    static QWindow* target() {
        if (auto* const window = QGuiApplication::focusWindow())
            return window;
        for (auto* const window : QGuiApplication::topLevelWindows()) {
            auto* const quick = qobject_cast<QQuickWindow*>(window);
            if (quick && quick->isVisible() && quick->activeFocusItem() && quick->activeFocusItem() != quick->contentItem())
                return quick;
        }
        return nullptr;
    }

    QString mouse(QPoint pos, Qt::MouseButtons buttons, Qt::MouseButton button, QEvent::Type type) {
        auto* window = buttons == Qt::NoButton && type != QEvent::MouseButtonRelease ? at(pos) : m_window.data();
        if (!window)
            window = at(pos);
        if (m_window && m_window != window)
            QWindowSystemInterface::handleLeaveEvent(m_window);
        m_window = window;
        if (!window)
            return u"no window"_s;
        QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::SynchronousDelivery>(
            window, QPointF(pos - window->position()), QPointF(pos), buttons, button, type);
        return u"%1 (flags %2)"_s.arg(window->title()).arg(int(window->flags()), 0, 16);
    }

    QPointer<QWindow> m_window;
    Qt::MouseButtons m_buttons;
};

QString run(QQmlEngine* engine, Tester* tester, const QString& code) {
    QQmlComponent component(engine);
    component.setData((u"import QtQuick\nimport Quickshell\nimport Quickshell.Wayland\nimport Caelestia\nimport Caelestia.Config\n"
                       u"import qs.components\nimport qs.services\nimport qs.utils\nimport qs.modules.nexus\n"
                       u"QtObject { function run() { "_s + code + u"\n} }"_s).toUtf8(),
        QUrl::fromLocalFile(shareDir() + u"/test.qml"_s));
    QQmlContext context(engine->rootContext());
    context.setContextProperty(u"test"_s, tester);
    const std::unique_ptr<QObject> object(component.create(&context));
    if (!object)
        return component.errorString();
    QVariant result;
    QMetaObject::invokeMethod(object.get(), "run", Q_RETURN_ARG(QVariant, result));
    if (result.canConvert<QJSValue>())
        result = result.value<QJSValue>().toVariant();
    const auto json = QJsonValue::fromVariant(result);
    if (json.isObject() || json.isArray()) {
        const auto document = json.isObject() ? QJsonDocument(json.toObject()) : QJsonDocument(json.toArray());
        return QString::fromUtf8(document.toJson(QJsonDocument::Compact));
    }
    return result.toString();
}

} // namespace

void startTesting(QQmlEngine* engine) {
    auto* const server = new QLocalServer(engine);
    auto* const tester = new Tester(engine);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(server, &QLocalServer::newConnection, server, [=] {
        while (auto* const socket = server->nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [=] {
                while (socket->canReadLine()) {
                    const auto code = QString::fromUtf8(socket->readLine());
                    socket->write(QJsonDocument(QJsonObject{ { u"ok"_s, true }, { u"text"_s, run(engine, tester, code) } })
                                      .toJson(QJsonDocument::Compact) + '\n');
                    socket->flush();
                }
            });
        }
    });
    server->listen(pipeName(u"caelestia-test"_s));
}

} // namespace caelestia::win

#include "testing.moc"
