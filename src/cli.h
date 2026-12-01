#pragma once

#include <QString>
#include <QStringList>
#include <optional>

namespace Cli {

// Handles headless CLI flags and subcommands (--help, --version, list, read,
// new) before QGuiApplication is constructed so they work without a display.
// Returns an exit code if handled, or std::nullopt when the GUI should start.
std::optional<int> maybeRun(int argc, char *argv[]);

// Extracts an optional positional file path from GUI arguments after Qt has
// stripped its own platform flags.
QString extractFileArgument(const QStringList &arguments);

} // namespace Cli
