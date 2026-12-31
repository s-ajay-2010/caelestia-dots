#include "winpaths.hpp"

#undef QStandardPaths

#include <qdir.h>
#include <qfileinfo.h>

QString WinStandardPaths::writableLocation(StandardLocation type) {
    const char* var = nullptr;
    switch (type) {
    case GenericConfigLocation:
        var = "XDG_CONFIG_HOME";
        break;
    case GenericDataLocation:
        var = "XDG_DATA_HOME";
        break;
    case GenericCacheLocation:
        var = "XDG_CACHE_HOME";
        break;
    case GenericStateLocation:
        var = "XDG_STATE_HOME";
        break;
    case RuntimeLocation:
        var = "XDG_RUNTIME_DIR";
        break;
    default:
        break;
    }
    if (var) {
        if (const auto dir = qEnvironmentVariable(var); !dir.isEmpty())
            return dir;
    }
    return QStandardPaths::writableLocation(type);
}

QStringList WinStandardPaths::locateAll(StandardLocation type, const QString& name, LocateOptions options) {
    const QFileInfo info(writableLocation(type) + u'/' + name);
    if (options.testFlag(LocateDirectory) ? info.isDir() : info.isFile())
        return { info.filePath() };
    return QStandardPaths::locateAll(type, name, options);
}
