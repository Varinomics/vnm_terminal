#pragma once

#include <QList>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace vnm_terminal {

struct Shell_option
{
    QString             id;
    QString             name;
    QString             family;
    QStringList         argv;
    QProcessEnvironment environment;
};

enum class Shell_search_scope
{
    installed,
    search_path,
};

/**
 * Finds installed interactive shells using the host's captured environment.
 * argv retains invocation paths, including symlinks, and is never a command
 * string. environment contains only the shell-specific overrides to apply to
 * the caller's launch environment. IDs remain stable across shell upgrades.
 * Discovery may run bounded native version probes; call outside the GUI thread.
 */
QList<Shell_option> discover_shells(const QProcessEnvironment& environment);

/**
 * Enumerates candidates without starting processes. The installed scope uses
 * the same candidate locations as discover_shells; Windows version validation
 * is deferred. The search_path scope preserves script launchers' explicit PATH
 * boundary, without adding account shells, registry installs or OS fallbacks.
 * Relative PATH entries must first be resolved against the launch directory.
 */
QList<Shell_option> discover_shell_candidates(
    const QProcessEnvironment& environment,
    Shell_search_scope        scope = Shell_search_scope::installed);

} // namespace vnm_terminal
