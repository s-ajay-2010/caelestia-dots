#pragma once

#include <qdir.h>
#include <qobject.h>

#include "singleton.hpp"

/// Stand-in for Quickshell's class of the same name. The Windows shell restarts to
/// reload, so there is only ever one generation.
class EngineGeneration : public QObject {
    Q_OBJECT

public:
    static EngineGeneration* instance();
    static EngineGeneration* findObjectGeneration(const QObject*) { return instance(); }

    /// Runs the reload phase that Variants, LazyLoader, Process and the windows wait for.
    void finish(QObject* root);

    QDir rootPath;
    SingletonRegistry singletonRegistry;
    bool reloadComplete = false;

signals:
    void reloadFinished();
    void firePostReload();

private:
    EngineGeneration() = default;
};
