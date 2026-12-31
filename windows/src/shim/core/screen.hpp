#pragma once

#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qscreen.h>

class QuickshellScreenInfo : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShellScreen)
    QML_UNCREATABLE("ShellScreen can only be obtained via Quickshell.screens")

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString serialNumber READ serialNumber CONSTANT)
    Q_PROPERTY(int x READ x NOTIFY geometryChanged)
    Q_PROPERTY(int y READ y NOTIFY geometryChanged)
    Q_PROPERTY(int width READ width NOTIFY geometryChanged)
    Q_PROPERTY(int height READ height NOTIFY geometryChanged)
    Q_PROPERTY(qreal physicalPixelDensity READ physicalPixelDensity NOTIFY geometryChanged)
    Q_PROPERTY(qreal logicalPixelDensity READ logicalPixelDensity NOTIFY geometryChanged)
    Q_PROPERTY(qreal devicePixelRatio READ devicePixelRatio NOTIFY geometryChanged)
    Q_PROPERTY(Qt::ScreenOrientation orientation READ orientation NOTIFY geometryChanged)
    Q_PROPERTY(Qt::ScreenOrientation primaryOrientation READ orientation NOTIFY geometryChanged)

public:
    explicit QuickshellScreenInfo(QScreen* screen, QObject* parent = nullptr);

    [[nodiscard]] QScreen* screen() const { return m_screen; }
    [[nodiscard]] QString name() const { return m_name; }
    [[nodiscard]] QString model() const;
    [[nodiscard]] QString serialNumber() const;
    [[nodiscard]] int x() const { return m_geometry.x(); }
    [[nodiscard]] int y() const { return m_geometry.y(); }
    [[nodiscard]] int width() const { return m_geometry.width(); }
    [[nodiscard]] int height() const { return m_geometry.height(); }
    [[nodiscard]] QRect geometry() const { return m_geometry; }
    [[nodiscard]] qreal physicalPixelDensity() const;
    [[nodiscard]] qreal logicalPixelDensity() const;
    [[nodiscard]] qreal devicePixelRatio() const;
    [[nodiscard]] Qt::ScreenOrientation orientation() const;

    Q_INVOKABLE [[nodiscard]] QString toString() const;

    /// Every connected screen, primary first.
    static const QList<QuickshellScreenInfo*>& all();
    static QuickshellScreenInfo* forScreen(const QScreen* screen);

signals:
    void geometryChanged();

private:
    QPointer<QScreen> m_screen;
    QString m_name;
    QRect m_geometry;
};

class ScreenTracker : public QObject {
    Q_OBJECT

public:
    static ScreenTracker* instance();
    QList<QuickshellScreenInfo*> screens;

signals:
    void screensChanged();

private:
    ScreenTracker();
    void update();
};
