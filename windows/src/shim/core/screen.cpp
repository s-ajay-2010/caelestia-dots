#include "screen.hpp"
#include "winutil.hpp"

#include <qguiapplication.h>
#include <qpointer.h>

#include <windows.h>

namespace {

QString deviceName(const QScreen* screen) {
    if (const auto* native = screen->nativeInterface<QNativeInterface::QWindowsScreen>()) {
        MONITORINFOEXW info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfoW(native->handle(), &info))
            return caelestia::win::connectorName(QString::fromWCharArray(info.szDevice));
    }
    return caelestia::win::connectorName(screen->name());
}

} // namespace

QuickshellScreenInfo::QuickshellScreenInfo(QScreen* screen, QObject* parent)
    : QObject(parent)
    , m_screen(screen)
    , m_name(deviceName(screen))
    , m_geometry(screen->geometry()) {
    connect(screen, &QScreen::geometryChanged, this, [this](const QRect& geometry) {
        m_geometry = geometry;
        emit geometryChanged();
    });
}

QString QuickshellScreenInfo::model() const {
    return m_screen ? m_screen->model() : QString();
}

QString QuickshellScreenInfo::serialNumber() const {
    return m_screen ? m_screen->serialNumber() : QString();
}

qreal QuickshellScreenInfo::physicalPixelDensity() const {
    return m_screen ? m_screen->physicalDotsPerInch() / 25.4 : 0;
}

qreal QuickshellScreenInfo::logicalPixelDensity() const {
    return m_screen ? m_screen->logicalDotsPerInch() / 25.4 : 0;
}

qreal QuickshellScreenInfo::devicePixelRatio() const {
    return m_screen ? m_screen->devicePixelRatio() : 1;
}

Qt::ScreenOrientation QuickshellScreenInfo::orientation() const {
    return m_screen ? m_screen->orientation() : Qt::PrimaryOrientation;
}

QString QuickshellScreenInfo::toString() const {
    return QStringLiteral("ShellScreen(%1)").arg(m_name);
}

const QList<QuickshellScreenInfo*>& QuickshellScreenInfo::all() {
    return ScreenTracker::instance()->screens;
}

QuickshellScreenInfo* QuickshellScreenInfo::forScreen(const QScreen* screen) {
    for (auto* const info : all()) {
        if (info->screen() == screen)
            return info;
    }
    return nullptr;
}

ScreenTracker* ScreenTracker::instance() {
    static auto* const s_instance = new ScreenTracker;
    return s_instance;
}

ScreenTracker::ScreenTracker()
    : QObject(qApp) {
    connect(qApp, &QGuiApplication::screenAdded, this, &ScreenTracker::update);
    connect(qApp, &QGuiApplication::screenRemoved, this, &ScreenTracker::update);
    update();
}

void ScreenTracker::update() {
    QList<QuickshellScreenInfo*> next;
    const auto current = QGuiApplication::screens();
    for (auto* const screen : current) {
        // Qt puts up a stand-in with no size while no monitor is connected
        if (screen->geometry().isEmpty())
            continue;
        QuickshellScreenInfo* info = nullptr;
        for (auto* const known : std::as_const(screens)) {
            if (known->screen() == screen)
                info = known;
        }
        next << (info ? info : new QuickshellScreenInfo(screen, this));
    }
    if (next == screens)
        return;
    const auto old = screens;
    screens = next;
    emit screensChanged();
    for (auto* const info : old) {
        if (!next.contains(info))
            info->deleteLater();
    }
}
