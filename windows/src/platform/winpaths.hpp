// Force-included into every C++ file of the port (see CMakeLists.txt).
//
// The shell and its library keep config, data, cache and state in the XDG folders.
// Qt sends those to AppData on Windows, which would split them from what the QML and
// the command line tool use, so the generic locations are redirected to the same
// XDG variables that main() sets.
#pragma once

#ifdef __cplusplus
#include <qstandardpaths.h>

class WinStandardPaths : public QStandardPaths {
public:
    static QString writableLocation(StandardLocation type);
    static QStringList locateAll(StandardLocation type, const QString& name, LocateOptions options = LocateFile);
};

#define QStandardPaths WinStandardPaths
#endif
