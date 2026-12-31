#pragma once

#include <qhash.h>
#include <qobject.h>
#include <qrect.h>
#include <qtimer.h>

#include <windows.h>

namespace caelestia::win {

/// Keeps maximised and tiled windows out of the frame, with invisible app bars.
/// Works on a thread of its own, as Explorer can take seconds to answer.
class ScreenReserve : public QObject {
    Q_OBJECT

public:
    static ScreenReserve* instance();

    void set(const void* owner, const QRect& screen, Qt::Edge edge, int size);
    void clear(const void* owner);

private:
    ScreenReserve();
    void apply();
    /// Has Explorer taken in every edge, and is each as far out as it can be? Asks again for those that are not.
    void check();
    /// Another bar, such as the taskbar, came, went or changed its size.
    void barsChanged() { m_check.start(); }
    static LRESULT CALLBACK barProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    static HWND createBar();

    struct Bar {
        QRect screen;
        Qt::Edge edge = Qt::TopEdge;
        int size = 0;
        int applied = -1;
        quintptr window = 0;
    };
    void remove(Bar& bar);
    QHash<const void*, Bar> m_bars;
    QTimer m_timer{ this };
    QTimer m_check{ this };
    int m_tries = 0;
};

/// True while the shell asks Explorer for something as an app bar. Our tray window must not come to the front then, or it
/// gets the question.
bool asksExplorer();

/// Hides the taskbar on every monitor. The previous state is kept in a file, so that
/// restoreTaskbar() also works from another process after a crash.
void hideTaskbar();
void restoreTaskbar();

/// Starts GlazeWM unless it runs already. stopTiler() only ends one that startTiler() started,
/// and GlazeWM then shows the windows of every workspace again.
void startTiler();
void stopTiler();

} // namespace caelestia::win
