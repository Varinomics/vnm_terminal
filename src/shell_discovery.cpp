#include "vnm_terminal/shell_discovery.h"
#include "vnm_terminal/internal/shell_discovery.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QSettings>

#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <cerrno>
#include <pwd.h>
#include <unistd.h>

#include <vector>
#endif

namespace {

using vnm_terminal::Shell_option;

QString executable_path(const QString& path)
{
    const QFileInfo file(path);
    if (path.isEmpty() || !file.isAbsolute() || !file.isFile() || !file.isExecutable()) {
        return {};
    }
    // Preserve the invocation name: sh may be a symlink to a shell which
    // chooses its language and startup behavior from argv[0].
    return QDir::cleanPath(file.absoluteFilePath());
}

Shell_option shell_option(
    const QString&             identity,
    const QString&             name,
    const QString&             program,
    const QStringList&         arguments = {},
    const QProcessEnvironment& environment = {})
{
    QString family = QFileInfo(program).fileName().toLower();
    if (family.endsWith(QStringLiteral(".exe"))) {
        family.chop(4);
    }
    if (family == QStringLiteral("pwsh")) {
        family = QStringLiteral("powershell");
    }
    QStringList argv{program};
    argv.append(arguments);
    return {identity, name, family, argv, environment};
}

QString posix_shell_path(const QString& path)
{
    const QString name = QFileInfo(path).fileName();
    if (name == QStringLiteral("nologin") || name == QStringLiteral("false") ||
        name == QStringLiteral("true"))
    {
        return {};
    }
    return executable_path(path);
}

Shell_option posix_shell_option(const QString& program)
{
    const QString name = QFileInfo(program).fileName();
    const QString label = name == QStringLiteral("bash") ? QStringLiteral("Bash") : name;
    // Account-shell symlinks often target versioned installation directories.
    // Keep their invocation path as the origin so upgrades retain user edits.
    const QString identity = QStringLiteral("posix:") +
        (name == QStringLiteral("bash") ? name : program);
    QStringList arguments;
#ifdef Q_OS_MACOS
    // Finder does not supply the PATH normally initialized by login profiles.
    if (name == QStringLiteral("bash") || name == QStringLiteral("zsh")) {
        arguments.append(QStringLiteral("-l"));
    }
#endif
    // Custom account shells receive no assumed script language or switches.
    // The terminal supplies interactive stdin/stderr and the selected cwd.
    return shell_option(identity, label, program, arguments);
}

QStringList path_executables(const QString& name, const QProcessEnvironment& environment)
{
    QStringList paths;
    for (QString directory : environment.value(QStringLiteral("PATH")).split(
             QDir::listSeparator(), Qt::SkipEmptyParts))
    {
#ifdef Q_OS_WIN
        if (directory.startsWith(QLatin1Char('"')) && directory.endsWith(QLatin1Char('"'))) {
            directory = directory.mid(1, directory.size() - 2);
        }
#endif
        if (QDir::isAbsolutePath(directory)) {
            const QString path = executable_path(QDir(directory).filePath(name));
            if (!path.isEmpty()) {
                paths.append(path);
            }
        }
    }
    return paths;
}

QList<Shell_option> path_shell_candidates(const QProcessEnvironment& environment)
{
#ifdef Q_OS_WIN
    const QStringList names{QStringLiteral("pwsh.exe"), QStringLiteral("powershell.exe"),
        QStringLiteral("cmd.exe"), QStringLiteral("bash.exe")};
#else
    const QStringList names{QStringLiteral("pwsh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("fish"), QStringLiteral("sh"), QStringLiteral("dash"), QStringLiteral("ksh"),
        QStringLiteral("csh"), QStringLiteral("tcsh")};
#endif
    QList<Shell_option> shells;
    QSet<QString> families;
    for (const QString& name : names) {
        const QString program = path_executables(name, environment).value(0);
        if (program.isEmpty()) {
            continue;
        }
        Shell_option shell = posix_shell_option(program);
        if (!families.contains(shell.family)) {
            families.insert(shell.family);
            shells.append(std::move(shell));
        }
    }
    return shells;
}

#ifdef Q_OS_WIN
QString executable_identity(const QString& path)
{
    return QFileInfo(path).canonicalFilePath().toCaseFolded();
}

QString probe_output(
    const QString& program, const QStringList& arguments, const QProcessEnvironment& environment)
{
    QProcess process;
    process.setProcessEnvironment(environment);
    process.setStandardErrorFile(QProcess::nullDevice());
    QByteArray output;
    bool overflow = false;
    QObject::connect(&process, &QProcess::readyReadStandardOutput, &process, [&] {
        const QByteArray bytes = process.readAllStandardOutput();
        if (bytes.size() > 4096 - output.size()) {
            overflow = true;
            process.kill();
            return;
        }
        output += bytes;
    });
    process.start(program, arguments, QIODevice::ReadOnly);
    const bool finished = process.waitForStarted(3000) && process.waitForFinished(3000);
    if (!finished) {
        process.kill();
        process.waitForFinished(1000);
    }
    if (!finished || overflow || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        return {};
    }
    return QString::fromUtf8(output).trimmed();
}

QStringList registry_installations(const QString& key, const QString& value, bool child_groups)
{
    QStringList paths;
    for (const QString& hive : {QStringLiteral("HKEY_CURRENT_USER"), QStringLiteral("HKEY_LOCAL_MACHINE")}) {
        for (const auto format : {QSettings::Registry64Format, QSettings::Registry32Format}) {
            QSettings settings(hive + QLatin1Char('\\') + key, format);
            if (child_groups) {
                for (const QString& group : settings.childGroups()) {
                    paths.append(settings.value(group + QLatin1Char('/') + value).toString());
                }
            }
            else {
                paths.append(settings.value(value).toString());
            }
        }
    }
    paths.removeAll(QString{});
    paths.removeDuplicates();
    return paths;
}
#endif

#ifndef Q_OS_WIN
QString platform_account_shell_path()
{
    const long suggested_size = sysconf(_SC_GETPW_R_SIZE_MAX);
    std::vector<char> buffer(suggested_size > 0 ? (std::size_t)suggested_size : 16 * 1024);
    struct passwd account {};
    struct passwd* result = nullptr;
    while (true) {
        const int status = getpwuid_r(getuid(), &account, buffer.data(), buffer.size(), &result);
        if (status == ERANGE) {
            buffer.resize(buffer.size() * 2);
            continue;
        }
        return status == 0 && result && account.pw_shell
            ? QString::fromLocal8Bit(account.pw_shell) : QString{};
    }
}
#endif

} // namespace

namespace vnm_terminal::shell_discovery_detail {

QList<Shell_option> posix_shells(
    const QString& account_shell, const QString& bash, const QString& fallback_shell,
    const QStringList& additional_shells)
{
    const QString bash_program = posix_shell_path(bash);
    QString primary = posix_shell_path(account_shell);
    if (primary.isEmpty()) {
        primary = posix_shell_path(fallback_shell);
    }
    if (primary.isEmpty()) {
        primary = bash_program;
    }
    QList<Shell_option> shells;
    if (!primary.isEmpty()) {
        shells.append(posix_shell_option(primary));
    }
    if (!bash_program.isEmpty() && QFileInfo(primary).fileName() != QStringLiteral("bash")) {
        shells.append(posix_shell_option(bash_program));
    }
    QSet<QString> families;
    for (const Shell_option& shell : shells) {
        families.insert(shell.family);
    }
    for (const QString& candidate : additional_shells) {
        const QString program = posix_shell_path(candidate);
        if (program.isEmpty()) {
            continue;
        }
        Shell_option shell = posix_shell_option(program);
        if (!families.contains(shell.family)) {
            families.insert(shell.family);
            shells.append(std::move(shell));
        }
    }
    return shells;
}

#ifdef Q_OS_WIN
QList<Shell_option> windows_shells(
    const QProcessEnvironment& environment,
    const QString& system_directory,
    const QStringList& powershell_candidates,
    const QStringList& git_roots,
    bool probe_versions)
{
    QList<Shell_option> shells;
    const QString cmd = executable_path(QDir(system_directory).filePath(QStringLiteral("cmd.exe")));
    if (!cmd.isEmpty()) {
        shells.append(shell_option(QStringLiteral("windows:cmd"), QStringLiteral("CMD"), cmd));
    }

    QSet<QString> inspected;
    QString powershell;
    QString powershell_label;
    for (const QString& candidate : powershell_candidates) {
        const QString program = executable_path(candidate);
        if (program.isEmpty() || inspected.contains(executable_identity(program))) {
            continue;
        }
        inspected.insert(executable_identity(program));
        if (!probe_versions) {
            powershell       = program;
            powershell_label = QStringLiteral("PowerShell");
            break;
        }
        const QString major = probe_output(program,
            {QStringLiteral("-NoLogo"), QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
             QStringLiteral("-Command"), QStringLiteral(
                 "if ($PSVersionTable.PSEdition -eq 'Core' -and "
                 "-not $PSVersionTable.PSVersion.PreReleaseLabel) { "
                 "[Console]::Write($PSVersionTable.PSVersion.Major) }")}, environment);
        bool valid = false;
        if (major.toInt(&valid) > 0 && valid) {
            powershell       = program;
            powershell_label = QStringLiteral("PowerShell %1").arg(major);
            break;
        }
    }
    if (powershell.isEmpty()) {
        powershell = executable_path(QDir(system_directory).filePath(
            QStringLiteral("WindowsPowerShell/v1.0/powershell.exe")));
        powershell_label = QStringLiteral("Windows PowerShell");
    }
    if (!powershell.isEmpty()) {
        shells.append(shell_option(QStringLiteral("windows:powershell"), powershell_label, powershell,
            {QStringLiteral("-NoLogo"), QStringLiteral("-NoExit")}));
    }

    inspected.clear();
    for (const QString& root : git_roots) {
        const QString bash = executable_path(QDir(root).filePath(QStringLiteral("bin/bash.exe")));
        const QString git  = executable_path(QDir(root).filePath(QStringLiteral("cmd/git.exe")));
        if (bash.isEmpty() || git.isEmpty() || inspected.contains(executable_identity(bash)) ||
            executable_path(QDir(root).filePath(QStringLiteral("usr/bin/bash.exe"))).isEmpty())
        {
            continue;
        }
        inspected.insert(executable_identity(bash));
        if (probe_versions) {
            const QString version = probe_output(git, {QStringLiteral("--version")}, environment);
            if (!version.startsWith(QStringLiteral("git version ")) || !version.contains(QStringLiteral(".windows."))) {
                continue;
            }
            if (!probe_output(bash, {QStringLiteral("--version")}, environment).startsWith(QStringLiteral("GNU bash,"))) {
                continue;
            }
        }
        // Git's bin/bash wrapper initializes its matching MSYSTEM, HOME and
        // PATH. Its login profile honors CHERE_INVOKING to keep the repo cwd.
        QProcessEnvironment overrides;
        overrides.insert(QStringLiteral("CHERE_INVOKING"), QStringLiteral("1"));
        shells.append(shell_option(QStringLiteral("windows:git-bash"), QStringLiteral("Git Bash"), bash,
            {QStringLiteral("--login"), QStringLiteral("-i")}, overrides));
        break;
    }
    return shells;
}
#endif

QList<Shell_option> discover_shells(
    const QProcessEnvironment& environment, const std::optional<QString>& account_shell_override,
    bool probe_versions)
{
#ifdef Q_OS_WIN
    (void)account_shell_override;
    wchar_t system_path[MAX_PATH + 1];
    const UINT length = GetSystemDirectoryW(system_path, MAX_PATH + 1);
    const QString system_directory = length > 0 && length <= MAX_PATH
        ? QString::fromWCharArray(system_path, (int)length) : QString{};

    QStringList powershell_candidates = path_executables(QStringLiteral("pwsh.exe"), environment);
    const auto installed_powershell = registry_installations(
        QStringLiteral("SOFTWARE\\Microsoft\\PowerShellCore\\InstalledVersions"),
        QStringLiteral("InstallLocation"), true);
    for (const QString& path : installed_powershell) {
        powershell_candidates.append(QDir(path).filePath(QStringLiteral("pwsh.exe")));
    }

    QStringList git_roots;
    for (const QString& executable : path_executables(QStringLiteral("git.exe"), environment) +
             path_executables(QStringLiteral("bash.exe"), environment))
    {
        QDir directory(QFileInfo(executable).absolutePath());
        for (int depth = 0; depth < 3; ++depth) {
            git_roots.append(directory.path());
            if (!directory.cdUp()) {
                break;
            }
        }
    }
    git_roots.append(registry_installations(
        QStringLiteral("SOFTWARE\\GitForWindows"), QStringLiteral("InstallPath"), false));

    QStringList installation_roots{environment.value(QStringLiteral("ProgramFiles")),
        environment.value(QStringLiteral("ProgramFiles(x86)"))};
    const QString local_app_data = environment.value(QStringLiteral("LOCALAPPDATA"));
    if (QDir::isAbsolutePath(local_app_data)) {
        installation_roots.append(QDir(local_app_data).filePath(QStringLiteral("Programs")));
    }
    for (const QString& root : installation_roots) {
        if (!QDir::isAbsolutePath(root)) {
            continue;
        }
        git_roots.append(QDir(root).filePath(QStringLiteral("Git")));
        const QDir powershell_root(QDir(root).filePath(QStringLiteral("PowerShell")));
        for (const QString& directory : powershell_root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            powershell_candidates.append(powershell_root.filePath(directory + QStringLiteral("/pwsh.exe")));
        }
    }
    return windows_shells(
        environment, system_directory, powershell_candidates, git_roots, probe_versions);
#else
    (void)probe_versions;
    QString bash = path_executables(QStringLiteral("bash"), environment).value(0);
    if (bash.isEmpty()) {
        bash = executable_path(QStringLiteral("/bin/bash"));
    }
    if (bash.isEmpty()) {
        bash = executable_path(QStringLiteral("/usr/bin/bash"));
    }
#ifdef Q_OS_MACOS
    QString fallback = executable_path(QStringLiteral("/bin/zsh"));
    if (fallback.isEmpty()) {
        fallback = bash.isEmpty() ? QStringLiteral("/bin/sh") : bash;
    }
#else
    const QString fallback = bash.isEmpty() ? QStringLiteral("/bin/sh") : bash;
#endif
    const QString account_shell = account_shell_override.has_value()
        ? *account_shell_override : platform_account_shell_path();
    QStringList additional;
    for (const Shell_option& candidate : path_shell_candidates(environment)) {
        additional.append(candidate.argv.first());
    }
    QFile system_shells(QStringLiteral("/etc/shells"));
    if (system_shells.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : system_shells.readAll().split('\n')) {
            const QString program = QString::fromLocal8Bit(line).trimmed();
            if (!program.startsWith(QLatin1Char('#')) && QDir::isAbsolutePath(program)) {
                additional.append(program);
            }
        }
    }
    return posix_shells(account_shell, bash, fallback, additional);
#endif
}

} // namespace vnm_terminal::shell_discovery_detail

namespace vnm_terminal {

QList<Shell_option> discover_shells(const QProcessEnvironment& environment)
{
    return shell_discovery_detail::discover_shells(environment, std::nullopt);
}

QList<Shell_option> discover_shell_candidates(
    const QProcessEnvironment& environment, Shell_search_scope scope)
{
    return scope == Shell_search_scope::search_path
        ? path_shell_candidates(environment)
        : shell_discovery_detail::discover_shells(environment, std::nullopt, false);
}

} // namespace vnm_terminal
