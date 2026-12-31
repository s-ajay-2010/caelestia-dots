#pragma once

#include <thread>

#include <qimage.h>
#include <qqmlintegration.h>

#include "model.hpp"
#include "qsmenu.hpp"
#include "traymenu.hpp"
#include "value.hpp"

namespace qs::service::sni {

namespace Status {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Passive = 0, Active = 1, NeedsAttention = 2 };
Q_ENUM_NS(Enum)
} // namespace Status

namespace Category {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Hardware = 0, SystemServices = 1, ApplicationStatus = 2, Communications = 3 };
Q_ENUM_NS(Enum)
} // namespace Category

class SystemTrayItem : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("SystemTrayItems can only be acquired from SystemTray")
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(qs::service::sni::Category::Enum category READ category CONSTANT)
    Q_PROPERTY(bool hasMenu READ hasMenu NOTIFY hasMenuChanged)
    Q_PROPERTY(bool onlyMenu READ onlyMenu CONSTANT)
    Q_PROPERTY(qs::menu::QsMenuHandle* menu READ menu CONSTANT)
    QS_VALUE(QString, title, {})
    QS_VALUE(QString, icon, {})
    QS_VALUE(QString, tooltipTitle, {})
    QS_VALUE(QString, tooltipDescription, {})
    QS_VALUE(qs::service::sni::Status::Enum, status, Status::Active)

public:
    explicit SystemTrayItem(QObject* parent);
    [[nodiscard]] Category::Enum category() const { return Category::ApplicationStatus; }
    /// False when the app's own menu can't be read. secondaryActivate() then opens that.
    [[nodiscard]] bool hasMenu() const { return m_hasMenu; }
    [[nodiscard]] bool onlyMenu() const { return false; }
    [[nodiscard]] qs::menu::QsMenuHandle* menu() { return &m_menu; }
    void setHasMenu(bool hasMenu);

    Q_INVOKABLE void activate();
    Q_INVOKABLE void secondaryActivate();
    Q_INVOKABLE void scroll(qint32, bool) const {}

    QString id;
    TrayTarget target;
    QByteArray guid;

signals:
    void hasMenuChanged();

private:
    void click(bool right) const;

    bool m_hasMenu = true;
    TrayMenu m_menu;
};

/// Tray icons. Apps send them to the first window of the taskbar's class, so we put one in
/// front, take a look, and pass everything on to the real taskbar.
class SystemTray : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(UntypedObjectModel* items READ items CONSTANT)

public:
    explicit SystemTray(QObject* parent = nullptr);
    ~SystemTray() override;
    [[nodiscard]] UntypedObjectModel* items() { return &m_items; }

    /// What an app says about its icon
    struct Change {
        quint32 what = 0; // NIM_ADD and so on
        quint32 flags = 0;
        TrayTarget target;
        QByteArray guid;
        QString program;
        QString tip;
        QImage icon;
        bool hasIcon = false;
        bool changesHidden = false;
        bool hidden = false;
        bool outOfReach = false;
    };
    void handle(const Change& change);

private:
    void prune();
    ObjectModel<SystemTrayItem> m_items{ this };
    std::thread m_thread;
};

} // namespace qs::service::sni
