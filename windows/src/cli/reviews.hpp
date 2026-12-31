#pragma once

#include <qstringlist.h>

/// How many YSWS reviews are waiting, for the dashboard. Does what .local/bin/ysws-reviews does on Linux and writes
/// the same ~/.cache/ysws-reviews.json, but the browser extension reads the sites:
///   (nothing)    all sites
///   site <name>  this one, the others stay
int reviews(const QStringList& args);
