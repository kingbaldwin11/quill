#pragma once

#include <QString>
#include <QStringList>

// Commands that need no display, for scripts and coding agents:
// quill convert, formats, info, skill. Each takes --json, exits 0 or 1, and
// writes errors to stderr.
bool isCliCommand(const QString &word);
int runCli(const QStringList &arguments);
QString cliSummary();
