#pragma once

#include <qmutex.h>
#include <qobject.h>
#include <qstring.h>

class QThread;

namespace caelestia::win {

/// Blurs behind the see-through windows of other programs.
///
/// Hyprland blurs with x-ray on, so a window shows the blurred wallpaper and never the windows below it.
/// Here each such window gets a window of ours right below it that holds that part of the blurred wallpaper.
class WindowBlur : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY changed)

public:
    /// Does nothing when it is not active, for previews
    explicit WindowBlur(bool active, QObject* parent = nullptr);
    ~WindowBlur() override;

    [[nodiscard]] bool enabled() const;
    void setEnabled(bool enabled);
    [[nodiscard]] QString wallpaper() const;
    void setWallpaper(const QString& path);

signals:
    void changed();

private:
    void notify();

    mutable QMutex m_mutex;
    bool m_enabled = false;
    QString m_wallpaper;
    QThread* m_thread = nullptr;
    unsigned long m_threadId = 0;
};

} // namespace caelestia::win
