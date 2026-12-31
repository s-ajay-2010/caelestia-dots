#pragma once

#include <qstringlist.h>

/// Records the screen until told to stop. Runs as a process of its own, so a recording
/// survives a restart of the shell.
int recordHost(const QStringList& args);
