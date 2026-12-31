#pragma once

#include <qobject.h>

namespace qs::menu {

class QsMenuEntry;

namespace platform {

/// Native menus are only used by QsMenuEntry.display(), which this shell never calls.
class PlatformMenuEntry : public QObject {
    Q_OBJECT

public:
    explicit PlatformMenuEntry(QsMenuEntry*) {}
    bool display(QObject*, int, int) { return false; }

signals:
    void closed();
};

} // namespace platform
} // namespace qs::menu
