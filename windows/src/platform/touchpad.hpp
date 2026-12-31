#pragma once

#include <functional>

#include <qhash.h>
#include <qlist.h>
#include <qobject.h>
#include <qpoint.h>

namespace caelestia::win {

/// Finds swipes of three or more fingers in what a touchpad reports. Lengths are in millimetres.
class SwipeFinder {
public:
    struct Finger {
        int id;
        QPointF pos;
    };
    /// Fingers that lie on the touchpad at this time, in ms
    void frame(double time, const QList<Finger>& fingers);
    /// Fingers can go away without a word
    void timeout(double time);

    /// The direction does not change during a swipe. False when nobody wants it.
    std::function<bool(int fingers, bool horizontal)> began;
    /// Way since the start, right and down positive
    std::function<void(double way)> moved;
    /// Speed at the end, in mm/s
    std::function<void(double speed)> ended;

private:
    void finish(double time);

    struct Step {
        double time;
        double way;
    };
    enum class State : quint8 { Waiting, Swiping, Ignored };
    State m_state = State::Waiting;
    QHash<int, QPointF> m_last;
    double m_lastTime = 0;
    double m_countSince = 0;
    int m_count = 0;
    QPointF m_way;
    bool m_horizontal = false;
    QList<Step> m_steps;
};

/// Swipes with three and four fingers on the touchpad, which Windows keeps to itself otherwise.
class Touchpad : public QObject {
    Q_OBJECT

public:
    /// Called on the touchpad's thread, so that a workspace follows the fingers without a detour.
    struct Listener {
        std::function<bool(int fingers, bool horizontal)> began;
        std::function<void(double way)> moved;
        std::function<void(double speed)> ended;
    };
    static void listen(const Listener& listener);
};

/// Turns off what Windows itself does for swipes with three and four fingers. The settings from before are kept in a
/// file, so that restoreWindowsSwipes() also works from another process after a crash.
void disableWindowsSwipes();
void restoreWindowsSwipes();

} // namespace caelestia::win
