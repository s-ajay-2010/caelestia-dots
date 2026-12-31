#include "screencopy.hpp"

#include <qquickwindow.h>
#include <qsgsimpletexturenode.h>
#include <qthreadpool.h>

#include <windows.h>
#include <dwmapi.h>

#include "screen.hpp"
#include "toplevel.hpp"

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 2
#endif

namespace qs::wayland {

namespace {

template <typename F> QImage paint(QSize size, F&& draw) {
    if (size.isEmpty())
        return {};
    auto* const screen = GetDC(nullptr);
    auto* const dc = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size.width();
    info.bmiHeader.biHeight = -size.height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    auto* const bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    QImage image;
    if (bitmap) {
        auto* const old = SelectObject(dc, bitmap);
        if (draw(dc, screen)) {
            GdiFlush();
            image = QImage(static_cast<const uchar*>(bits), size.width(), size.height(), QImage::Format_RGB32).copy();
        }
        SelectObject(dc, old);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return image;
}

QImage grabScreen(const QRect& rect) {
    return paint(rect.size(), [&](HDC dc, HDC screen) {
        return BitBlt(dc, 0, 0, rect.width(), rect.height(), screen, rect.x(), rect.y(), SRCCOPY) != 0;
    });
}

QImage grabWindow(HWND window) {
    if (!IsWindow(window) || IsIconic(window))
        return {};
    RECT outer{};
    RECT frame{};
    GetWindowRect(window, &outer);
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))))
        frame = outer;
    const auto image = paint(QSize(outer.right - outer.left, outer.bottom - outer.top), [&](HDC dc, HDC) {
        return PrintWindow(window, dc, PW_RENDERFULLCONTENT) != 0;
    });
    // Without the invisible resize border around the window
    return image.copy(frame.left - outer.left, frame.top - outer.top, frame.right - frame.left, frame.bottom - frame.top);
}

} // namespace

ScreencopyView::ScreencopyView(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
    m_timer.setInterval(66);
    connect(&m_timer, &QTimer::timeout, this, &ScreencopyView::captureFrame);
    connect(this, &QQuickItem::visibleChanged, this, &ScreencopyView::captureFrame);
}

void ScreencopyView::componentComplete() {
    QQuickItem::componentComplete();
    captureFrame();
}

void ScreencopyView::setCaptureSource(QObject* source) {
    if (source == m_source)
        return;
    m_source = source;
    emit captureSourceChanged();
    if (!source)
        setImage({});
    captureFrame();
}

void ScreencopyView::setLive(bool live) {
    if (live == m_live)
        return;
    m_live = live;
    if (live)
        m_timer.start();
    else
        m_timer.stop();
    emit liveChanged();
}

void ScreencopyView::setConstraintSize(QSizeF size) {
    if (size == m_constraint)
        return;
    m_constraint = size;
    emit constraintSizeChanged();
    updateSize();
}

void ScreencopyView::captureFrame() {
    if (!isComponentComplete() || m_busy || !m_source || (!isVisible() && hasContent()))
        return;

    std::function<QImage()> grab;
    if (const auto* const toplevel = qobject_cast<Toplevel*>(m_source.data()))
        grab = [window = reinterpret_cast<HWND>(toplevel->handle)] { return grabWindow(window); };
    else if (const auto* const screen = qobject_cast<QuickshellScreenInfo*>(m_source.data()))
        grab = [rect = screen->geometry()] { return grabScreen(rect); };
    else
        return;

    m_busy = true;
    // A window that hangs would hang us with it, so never on this thread
    QThreadPool::globalInstance()->start([self = QPointer(this), source = m_source, grab] {
        const auto image = grab();
        QMetaObject::invokeMethod(
            qApp,
            [self, source, image] {
                if (!self)
                    return;
                self->m_busy = false;
                if (self->m_source != source)
                    self->captureFrame();
                else if (!image.isNull())
                    self->setImage(image);
            },
            Qt::QueuedConnection);
    });
}

void ScreencopyView::setImage(const QImage& image) {
    const bool had = hasContent();
    const auto size = m_image.size();
    m_image = image;
    m_dirty = true;
    if (had != hasContent())
        emit hasContentChanged();
    if (size != m_image.size()) {
        emit sourceSizeChanged();
        updateSize();
    }
    update();
}

void ScreencopyView::updateSize() {
    QSizeF size = m_image.size();
    if (!m_constraint.isEmpty() && !size.isEmpty())
        size.scale(m_constraint, Qt::KeepAspectRatio);
    setImplicitSize(size.width(), size.height());
}

QSGNode* ScreencopyView::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    auto* node = static_cast<QSGSimpleTextureNode*>(old);
    if (m_image.isNull()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        m_dirty = true;
    }
    if (m_dirty) {
        // Mipmaps, as previews are much smaller than the window
        node->setTexture(window()->createTextureFromImage(m_image, QQuickWindow::TextureHasMipmaps));
        node->texture()->setMipmapFiltering(QSGTexture::Linear);
        node->setFiltering(QSGTexture::Linear);
        m_dirty = false;
    }
    node->setRect(boundingRect());
    return node;
}

} // namespace qs::wayland
