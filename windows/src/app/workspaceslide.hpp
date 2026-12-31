#pragma once

#include <atomic>

#include <qobject.h>

#include "desktop.hpp"

class QThread;

namespace caelestia::win {

/// Slides from one workspace to the next, like Hyprland.
///
/// GlazeWM hides the windows of one workspace and then shows those of the other, with a few frames of bare
/// wallpaper in between. This covers the monitor meanwhile with the wallpaper and live copies of the windows, which
/// the compositor draws. It is below the shell's own panels, and clicks go through it.
///
/// In the same way windows glide to their new places when GlazeWM tiles them differently.
class WorkspaceSlide : public QObject {
    Q_OBJECT

public:
    explicit WorkspaceSlide(QObject* parent = nullptr);
    ~WorkspaceSlide() override;

    /// Calls request.go on the main thread once the screen is covered, or at once if it can't be.
    void start(const WorkspaceSwitch& request);
    /// The same for windows that change their places on a workspace.
    void rearrange(const Rearrangement& request);
    /// The workspaces follow the fingers until endSwipe(). Ways and speeds are in workspaces, positive to the next one.
    void beginSwipe(const WorkspaceStrip& strip);
    /// From any thread
    void swipe(double way) { m_way = way; }
    void endSwipe(double way, double speed);
    /// How many workspaces further a swipe ends. from is where it began, unless that was in the middle of a slide.
    [[nodiscard]] static int landing(double way, double speed, double from = 0);
    [[nodiscard]] bool available() const { return m_threadId != 0; }
    /// The wallpaper to blur behind see-through windows, or nothing.
    void setBlur(const QString& wallpaper);

private:
    QThread* m_thread = nullptr;
    unsigned long m_threadId = 0;
    std::atomic<double> m_way = 0;
};

} // namespace caelestia::win
