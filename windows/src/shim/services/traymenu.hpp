#pragma once

#include <atomic>
#include <memory>
#include <functional>

#include <qelapsedtimer.h>
#include <qlist.h>
#include <qobject.h>
#include <qstringlist.h>
#include <qtimer.h>

#include "model.hpp"
#include "qsmenu.hpp"

namespace qs::service::sni {

/// Where an app wants the clicks on its icon
struct TrayTarget {
    quintptr window = 0;
    quint32 uid = 0;
    quint32 message = 0;
    quint32 version = 0;

    /// Sends a mouse message about the icon, at the pointer.
    void send(quint32 event) const;
    void click(bool right) const;
};

struct TrayMenuItem {
    QString text;
    bool separator = false;
    bool enabled = true;
    bool submenu = false;
    bool checkable = false;
    bool checked = false;
    QList<TrayMenuItem> children;

    bool operator==(const TrayMenuItem& other) const {
        return text == other.text && separator == other.separator && enabled == other.enabled && submenu == other.submenu &&
               checkable == other.checkable && checked == other.checked && children == other.children;
    }
};

/// Apps draw their own tray menus on Windows and there is no way to ask for the contents. So this opens the real menu
/// where nobody sees it, reads it the way a screen reader does, and closes it again. A click opens it once more
/// and presses the same item there. That works for Windows' own menus, for Electron and for Steam.
///
/// A menu closes unless it gets the focus, which goes back within a moment. Keys typed meanwhile wait.
namespace traymenu {

/// done gets false when there is nothing to read. The first call comes without the submenus, the last one with them.
void read(const TrayTarget& target, QObject* context, std::function<void(bool ok, const QList<TrayMenuItem>&, bool last)> done,
    std::shared_ptr<const std::atomic_bool> wanted = {});
/// The texts from the top menu down to the item. index tells apart items with the same text
void press(const TrayTarget& target, const QStringList& path, const QList<int>& index);
/// Runs with more rights than the shell, so that its menu could be opened but neither read nor closed.
[[nodiscard]] bool outOfReach(quintptr window);

} // namespace traymenu

class TrayMenuEntry : public qs::menu::QsMenuEntry {
    Q_OBJECT

public:
    explicit TrayMenuEntry(QObject* parent, TrayMenuItem item = {}, TrayMenuEntry* above = nullptr);

    [[nodiscard]] bool isSeparator() const override { return m_item.separator; }
    [[nodiscard]] bool enabled() const override { return m_item.enabled && (!m_item.submenu || !m_item.children.isEmpty()); }
    [[nodiscard]] QString text() const override { return m_item.text; }
    [[nodiscard]] qs::menu::QsMenuButtonType::Enum buttonType() const override;
    [[nodiscard]] Qt::CheckState checkState() const override { return m_item.checked ? Qt::Checked : Qt::Unchecked; }
    [[nodiscard]] bool hasChildren() const override { return !m_item.children.isEmpty(); }
    [[nodiscard]] ObjectModel<qs::menu::QsMenuEntry>* children() override { return &m_children; }

    /// Keeps the entries that stay the same, so an open popout does not flicker.
    void setItems(const QList<TrayMenuItem>& items);

signals:
    void pressed(const QStringList& path, const QList<int>& index);

private:
    void setItem(const TrayMenuItem& item);
    void press(QStringList path, QList<int> index);

    TrayMenuItem m_item;
    TrayMenuEntry* m_above;
    ObjectModel<qs::menu::QsMenuEntry> m_children{ this };
};

/// The menu of one icon. Reads it when a popout wants to show it.
class TrayMenu : public qs::menu::QsMenuHandle {
    Q_OBJECT

public:
    explicit TrayMenu(QObject* parent, std::function<TrayTarget()> target);
    [[nodiscard]] qs::menu::QsMenuEntry* menu() override { return &m_root; }

signals:
    /// The app has no menu, or one that can't be read
    void failed();

private:
    void wait();
    void read();

    std::function<TrayTarget()> m_target;
    TrayMenuEntry m_root{ this };
    QTimer m_delay;
    QElapsedTimer m_waiting;
    qint64 m_readAt = 0;
    bool m_reading = false;
    bool m_open = false;
    std::shared_ptr<std::atomic_bool> m_wanted; // For the reading that goes on
    bool m_worked = false;
    int m_failures = 0;
};

} // namespace qs::service::sni
