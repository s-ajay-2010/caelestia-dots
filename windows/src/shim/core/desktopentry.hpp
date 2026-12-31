#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>

#include "model.hpp"

class DesktopAction : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QString icon MEMBER icon CONSTANT)
    Q_PROPERTY(QString execString READ execString CONSTANT)
    Q_PROPERTY(QStringList command MEMBER command CONSTANT)

public:
    using QObject::QObject;
    [[nodiscard]] QString execString() const { return command.join(u' '); }
    Q_INVOKABLE void execute() const;

    QString id;
    QString name;
    QString icon;
    QStringList command;
};

/// An app from the Start menu, in the shape of a freedesktop desktop entry.
class DesktopEntry : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("DesktopEntry instances must be retrieved from DesktopEntries")
    Q_PROPERTY(QString id MEMBER id NOTIFY changed)
    Q_PROPERTY(QString name MEMBER name NOTIFY changed)
    Q_PROPERTY(QString genericName MEMBER genericName NOTIFY changed)
    Q_PROPERTY(QString startupClass MEMBER startupClass NOTIFY changed)
    Q_PROPERTY(bool noDisplay MEMBER noDisplay NOTIFY changed)
    Q_PROPERTY(QString comment MEMBER comment NOTIFY changed)
    Q_PROPERTY(QString icon MEMBER icon NOTIFY changed)
    Q_PROPERTY(QString execString READ execString NOTIFY changed)
    Q_PROPERTY(QStringList command MEMBER command NOTIFY changed)
    Q_PROPERTY(QString workingDirectory MEMBER workingDirectory NOTIFY changed)
    Q_PROPERTY(bool runInTerminal MEMBER runInTerminal NOTIFY changed)
    Q_PROPERTY(QStringList categories MEMBER categories NOTIFY changed)
    Q_PROPERTY(QStringList keywords MEMBER keywords NOTIFY changed)
    Q_PROPERTY(QList<DesktopAction*> actions MEMBER actions NOTIFY changed)

public:
    using QObject::QObject;
    [[nodiscard]] QString execString() const { return command.join(u' '); }
    Q_INVOKABLE void execute() const;

    QString id;
    QString name;
    QString genericName;
    QString startupClass;
    bool noDisplay = false;
    QString comment;
    QString icon;
    QStringList command;
    QString workingDirectory;
    bool runInTerminal = false;
    QStringList categories;
    QStringList keywords;
    QList<DesktopAction*> actions;
    QString target; // exe, when there is one

signals:
    void changed();
};

class DesktopEntries : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(UntypedObjectModel* applications READ applications CONSTANT)

public:
    explicit DesktopEntries(QObject* parent = nullptr);

    [[nodiscard]] UntypedObjectModel* applications();
    Q_INVOKABLE static DesktopEntry* byId(const QString& id);
    Q_INVOKABLE static DesktopEntry* heuristicLookup(const QString& name);

signals:
    void applicationsChanged();
};
