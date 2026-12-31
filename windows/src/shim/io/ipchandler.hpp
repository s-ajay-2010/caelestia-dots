#pragma once

#include <qobject.h>
#include <qqmlintegration.h>

#include "reload.hpp"

/// Functions declared inside are callable with `caelestia shell ipc <target> <function> [args]`.
class IpcHandler : public PostReloadHook {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString target READ target WRITE setTarget NOTIFY targetChanged)

public:
    explicit IpcHandler(QObject* parent = nullptr);
    ~IpcHandler() override;

    void onPostReload() override {}

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] QString target() const { return m_target; }
    void setTarget(const QString& target);

    struct Reply {
        bool ok = false;
        QString text;
    };
    static Reply call(const QString& target, const QString& function, const QStringList& args);
    static QString list();

    /// Answers the command line tool. One JSON object per line, both ways.
    static void listen();

signals:
    void enabledChanged();
    void targetChanged();

private:
    bool m_enabled = true;
    QString m_target;
};
