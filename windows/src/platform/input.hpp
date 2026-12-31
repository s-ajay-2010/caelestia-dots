#pragma once

#include <atomic>

#include <qhash.h>
#include <qmutex.h>
#include <qobject.h>
#include <qpoint.h>
#include <qregion.h>
#include <qset.h>
#include <qstringlist.h>

class QWindow;

namespace caelestia::win {

/// Makes a window the foreground one. Windows refuses that to processes that did not
/// just get input, so this sends a key nobody uses first.
void takeForeground(quintptr window);

/// Lets others take the focus by themselves, until the next input. For all of them, as Windows only remembers the last
/// process that was named. False if Windows did not let us, see claimInput().
bool allowForeground();

/// Makes this the process with the last input, by a key nobody uses. Takes a moment.
void claimInput();

/// Presses a key combination such as "win+v", whatever modifiers are held right now.
void sendKeys(const QString& keys);

/// Tells the overlay windows when the mouse is over a part of them that takes input.
/// Windows has no input regions for windows of other processes to shine through, so
/// each overlay is click-through until the pointer is over its mask.
class MouseHook : public QObject {
    Q_OBJECT

public:
    static MouseHook* instance();

    /// Region in screen coordinates
    void set(const QWindow* window, const QRegion& region);
    void remove(const QWindow* window);
    [[nodiscard]] bool over(const QWindow* window) const;
    /// Would a click at pos go to this window? Always for windows that are not overlays
    [[nodiscard]] bool takes(const QWindow* window, QPoint pos) const;

    // Called on the hook thread
    void moved(QPoint pos);
    void button(QPoint pos, bool down);
    /// Win + a mouse button moves or resizes the window below. True when the click is used up.
    bool drag(QPoint pos, bool down, bool resize);
    [[nodiscard]] bool dragging() const { return m_dragging; }
    /// Uses up the next click and reports it with picked().
    void pick() { m_picking = true; }
    bool takePick(QPoint pos, bool down);

signals:
    void hoverChanged(const QWindow* window, bool inside);
    void pressed(QPoint pos);
    void dragStarted(QPoint pos, bool resize);
    void dragMoved(QPoint pos);
    void dragEnded();
    void picked(QPoint pos);

private:
    MouseHook();
    void evaluate(QPoint pos);

    struct Entry {
        QRegion region;
        bool inside = false;
    };
    mutable QMutex m_mutex;
    QHash<const QWindow*, Entry> m_entries;
    int m_buttons = 0;
    std::atomic_bool m_dragging = false;
    std::atomic_bool m_movePending = false;
    std::atomic<QPoint> m_dragPos;
    std::atomic_bool m_picking = false;
    bool m_pickDown = false;
};

/// Global shortcuts, including the ones on the Windows key. An action is a string that
/// the receiver makes sense of.
class KeyboardHook : public QObject {
    Q_OBJECT

public:
    static KeyboardHook* instance();

    struct Binding {
        int modifiers = 0; // MOD_WIN, MOD_CONTROL, MOD_ALT, MOD_SHIFT
        int key = 0;       // Virtual key
        QStringList actions;
        bool repeat = false;
    };
    /// "win+shift+left" to a binding without actions. Key is 0 when it can't be parsed.
    [[nodiscard]] static Binding parse(const QString& keys);
    void setBindings(const QList<Binding>& bindings);
    /// Stops handling the Windows key, e.g. while a game is on.
    void setEnabled(bool enabled);

    [[nodiscard]] bool enabled() const;
    // Stand in for keys, so the wheel can have shortcuts
    static constexpr int k_wheelUp = 0x100;
    static constexpr int k_wheelDown = 0x101;
    /// Hook thread. True when the key is used up.
    bool key(int vk, bool down);

    /// Windows gets a key together with Win, so letting go of Win opens nothing.
    void passOn() { m_passedOn = true; }

    /// Keeps back what is typed while something else has the focus for a moment. It arrives after holdKeys(false).
    void holdKeys(bool hold);
    /// Has something been typed since?
    [[nodiscard]] bool holdsKeys() const;
    /// Hook thread. True when the key has to wait.
    bool holdBack(int vk, int scan, bool extended, bool down);

signals:
    void triggered(const QStringList& actions);
    void released(const QStringList& actions);
    /// The Windows key was pressed and let go on its own
    void superTapped();
    /// Caps Lock, Num Lock or the layout may have changed
    void lockKeys();

private:
    KeyboardHook() = default;
    void start();

    mutable QMutex m_mutex;
    QList<Binding> m_bindings;
    QHash<int, QStringList> m_held;
    bool m_enabled = true;
    bool m_started = false;
    bool m_superAlone = false;
    std::atomic_bool m_passedOn = false;

    struct Key {
        int vk;
        int scan;
        bool extended;
        bool down;
    };
    mutable QMutex m_holdMutex;
    QList<Key> m_heldBack;
    unsigned long long m_holdUntil = 0; // Should nobody let go
};

} // namespace caelestia::win
