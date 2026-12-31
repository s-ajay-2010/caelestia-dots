#pragma once

#include <qimage.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qquickitem.h>
#include <qtimer.h>

namespace qs::wayland {

/// Shows a screen or a window. Windows are asked to draw themselves, so ones that are
/// covered or on another workspace work too.
class ScreencopyView : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* captureSource READ captureSource WRITE setCaptureSource NOTIFY captureSourceChanged)
    Q_PROPERTY(bool paintCursor MEMBER m_cursor NOTIFY paintCursorChanged)
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(bool hasContent READ hasContent NOTIFY hasContentChanged)
    Q_PROPERTY(QSize sourceSize READ sourceSize NOTIFY sourceSizeChanged)
    Q_PROPERTY(QSizeF constraintSize READ constraintSize WRITE setConstraintSize NOTIFY constraintSizeChanged)

public:
    explicit ScreencopyView(QQuickItem* parent = nullptr);

    [[nodiscard]] QObject* captureSource() const { return m_source; }
    void setCaptureSource(QObject* source);
    [[nodiscard]] bool live() const { return m_live; }
    void setLive(bool live);
    [[nodiscard]] bool hasContent() const { return !m_image.isNull(); }
    [[nodiscard]] QSize sourceSize() const { return m_image.size(); }
    [[nodiscard]] QSizeF constraintSize() const { return m_constraint; }
    void setConstraintSize(QSizeF size);

    Q_INVOKABLE void captureFrame();

signals:
    void captureSourceChanged();
    void paintCursorChanged();
    void liveChanged();
    void hasContentChanged();
    void sourceSizeChanged();
    void constraintSizeChanged();
    void stopped();

protected:
    void componentComplete() override;
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    void setImage(const QImage& image);
    void updateSize();

    QPointer<QObject> m_source;
    QImage m_image;
    QSizeF m_constraint;
    QTimer m_timer;
    bool m_live = false;
    bool m_cursor = false;
    bool m_busy = false;
    bool m_dirty = false;
};

} // namespace qs::wayland
