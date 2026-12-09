#pragma once

#include "vnm_terminal/shell_discovery.h"

#include <optional>

namespace vnm_terminal::shell_discovery_detail {

QList<Shell_option> posix_shells(
    const QString&     account_shell,
    const QString&     bash,
    const QString&     fallback_shell,
    const QStringList& additional_shells = {});

QList<Shell_option> discover_shells(
    const QProcessEnvironment&   environment,
    const std::optional<QString>& account_shell,
    bool                         probe_versions = true);

#ifdef Q_OS_WIN
QList<Shell_option> windows_shells(
    const QProcessEnvironment& environment,
    const QString&             system_directory,
    const QStringList&         powershell_candidates,
    const QStringList&         git_roots,
    bool                       probe_versions = true);
#endif

} // namespace vnm_terminal::shell_discovery_detail
