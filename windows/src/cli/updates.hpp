#pragma once

#include <qstringlist.h>

/// The settings' Updates page, on top of winget. Does what .local/bin/caelestia-updates does
/// on Linux and writes the same state file:
///   check | update --all | update <package id> | terminal [package id]
int updates(const QStringList& args);
