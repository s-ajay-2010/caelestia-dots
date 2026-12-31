#pragma once

#include <qstringlist.h>

/// Google Calendar and Tasks for the dashboard's calendar. Does what .local/bin/gcal does on Linux and writes the
/// same ~/.cache/gcal.json:
///   auth                                      signs in once, in the browser
///   sync
///   add-event <date> <title> [HH:MM [HH:MM]]  all day without times
///   add-task <date> <title>
///   delete-event <calendar> <event>           one occurrence of a repeating event
///   delete-task <list> <task>
/// Needs an OAuth client of the type "Desktop app" in ~/.config/caelestia/gcal/client_secret.json. The sign-in is
/// kept in ~/.local/state/caelestia/gcal-token.dat, encrypted for this Windows user.
int gcal(const QStringList& args);
