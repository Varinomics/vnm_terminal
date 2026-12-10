#include "vnm_terminal/shell_discovery.h"
#include "vnm_terminal/internal/shell_discovery.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

#include <algorithm>
#include <iostream>

namespace {

bool check(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
    }
    return condition;
}

#ifdef Q_OS_UNIX
QString executable(const QTemporaryDir& workspace, const QString& name)
{
    const QString path = workspace.filePath(name);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write("#!/bin/sh\n") < 0) {
        return {};
    }
    file.close();
    return QFile::setPermissions(path,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner) ? path : QString{};
}

bool posix_candidates_preserve_launch_semantics()
{
    QTemporaryDir workspace;
    if (!check(workspace.isValid(), "temporary shell directory is available")) {
        return false;
    }
    const QString account = executable(workspace, QStringLiteral("custom shell/fish"));
    const QString bash    = executable(workspace, QStringLiteral("quoted \"directory/bash"));
    const QString zsh     = executable(workspace, QStringLiteral("tools/zsh"));
    const QString dash    = executable(workspace, QStringLiteral("tools/dash"));
    const QString nologin = executable(workspace, QStringLiteral("tools/nologin"));
    if (account.isEmpty() || bash.isEmpty() || zsh.isEmpty() || dash.isEmpty() || nologin.isEmpty()) {
        return check(false, "shell fixtures are executable files");
    }
    const auto shells = vnm_terminal::shell_discovery_detail::posix_shells(
        account, bash, bash, {zsh, dash, bash, nologin, QStringLiteral("relative/sh")});
    bool ok = check(shells.size() == 4, "distinct installed shell families are listed once");
    if (shells.size() != 4) {
        return false;
    }
    ok &= check(shells[0].argv == QStringList{account}, "custom account shell receives no assumed switches");
    ok &= check(shells[1].argv.first() == bash, "spaces and quotes remain executable-path data");
    ok &= check(shells[1].id == QStringLiteral("posix:bash"), "Bash discovery keeps its stored identity");
    ok &= check(shells[2].family == QStringLiteral("zsh"), "additional installed shells retain their family");
    ok &= check(shells[3].argv == QStringList{dash}, "other shells use their own invocation name");
    ok &= check(shells[0].environment.isEmpty(), "ambient environment is not copied into a shell option");
#ifdef Q_OS_MACOS
    ok &= check(shells[1].argv.value(1) == QStringLiteral("-l"), "macOS Bash initializes its login environment");
    ok &= check(shells[2].argv.value(1) == QStringLiteral("-l"), "macOS zsh initializes its login environment");
#else
    ok &= check(shells[1].argv.size() == 1, "Bash runs interactively through its terminal stdin");
#endif
    const auto fallback = vnm_terminal::shell_discovery_detail::posix_shells(nologin, bash, bash);
    ok &= check(fallback.size() == 1 && fallback.first().argv.first() == bash,
        "non-login accounts use the available interactive fallback");
    const QString account_bash = executable(workspace, QStringLiteral("account/bash"));
    const auto primary = vnm_terminal::shell_discovery_detail::posix_shells(account_bash, bash, bash);
    ok &= check(primary.size() == 1 && primary.first().argv.first() == account_bash,
        "account Bash takes precedence over a second installation");
    return ok;
}

bool discovery_keeps_stable_symlinks_and_captured_path()
{
    QTemporaryDir workspace;
    if (!check(workspace.isValid(), "temporary shell directory is available")) {
        return false;
    }
    const QString first  = executable(workspace, QStringLiteral("versions/one/bash"));
    const QString second = executable(workspace, QStringLiteral("versions/two/bash"));
    const QString account = executable(workspace, QStringLiteral("account/fish"));
    const QString stable = workspace.filePath(QStringLiteral("tools/bash"));
    if (!QDir().mkpath(QFileInfo(stable).absolutePath()) || !QFile::link(first, stable)) {
        return check(false, "stable executable symlink can be created");
    }
    QProcessEnvironment environment;
    environment.insert(QStringLiteral("PATH"), QFileInfo(stable).absolutePath());
    environment.insert(QStringLiteral("PRIVATE_HOST_VALUE"), QStringLiteral("not a shell override"));
    bool ok = true;
    for (int generation = 0; generation < 2; ++generation) {
        const auto shells = vnm_terminal::shell_discovery_detail::discover_shells(environment, account);
        const auto bash = std::find_if(shells.cbegin(), shells.cend(), [](const auto& shell) {
            return shell.id == QStringLiteral("posix:bash");
        });
        ok &= check(bash != shells.cend() && bash->argv.first() == stable,
            "captured PATH preserves a stable symlink across installation upgrades");
        for (const auto& shell : shells) {
            ok &= check(!shell.environment.contains(QStringLiteral("PRIVATE_HOST_VALUE")),
                "catalog options do not expose the captured host environment");
        }
        if (generation == 0 && (!QFile::remove(stable) || !QFile::link(second, stable))) {
            return check(false, "stable executable symlink can move to a new installation");
        }
    }
    return ok;
}

bool script_candidates_respect_the_launch_environment()
{
    QTemporaryDir workspace;
    if (!check(workspace.isValid(), "temporary PATH is available")) {
        return false;
    }
    QProcessEnvironment environment;
    environment.insert(QStringLiteral("PATH"), workspace.path());
    using vnm_terminal::Shell_search_scope;
    bool ok = check(vnm_terminal::discover_shell_candidates(
        environment, Shell_search_scope::search_path).isEmpty(),
        "script candidates do not escape an explicit empty PATH directory");
    const QString bash = executable(workspace, QStringLiteral("bash"));
    const QString pwsh = executable(workspace, QStringLiteral("pwsh"));
    const auto shells = vnm_terminal::discover_shell_candidates(environment, Shell_search_scope::search_path);
    if (!check(shells.size() == 2, "script candidates only include the captured PATH")) {
        return false;
    }
    ok &= check(shells[0].family == QStringLiteral("powershell") && shells[0].argv.first() == pwsh,
        "PowerShell's invocation name maps to the shared family");
    ok &= check(shells[1].family == QStringLiteral("bash") && shells[1].argv.first() == bash,
        "script Bash resolves against the captured PATH, ahead of the account shell");
    QFile::remove(pwsh);
    const auto after_removal = vnm_terminal::discover_shell_candidates(environment, Shell_search_scope::search_path);
    ok &= check(after_removal.size() == 1 && after_removal.first().family == QStringLiteral("bash"),
        "a removed runner is not replaced from a system installation");
    return ok;
}
#endif

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    bool ok = true;
#ifdef Q_OS_UNIX
    ok &= posix_candidates_preserve_launch_semantics();
    ok &= discovery_keeps_stable_symlinks_and_captured_path();
    ok &= script_candidates_respect_the_launch_environment();
#endif
#ifdef Q_OS_WIN
    wchar_t system_path[MAX_PATH + 1];
    const UINT length = GetSystemDirectoryW(system_path, MAX_PATH + 1);
    if (!check(length > 0 && length <= MAX_PATH, "Windows system directory is available")) {
        return 1;
    }
    const QString system_directory = QString::fromWCharArray(system_path, (int)length);
    const auto fallback = vnm_terminal::shell_discovery_detail::windows_shells(
        QProcessEnvironment::systemEnvironment(), system_directory, {}, {});
    ok &= check(fallback.size() == 2 && fallback[0].family == QStringLiteral("cmd") &&
        fallback[1].family == QStringLiteral("powershell"),
        "Windows system shells remain discoverable without PATH installations");
#endif
    const auto shells = vnm_terminal::discover_shells(QProcessEnvironment::systemEnvironment());
    QSet<QString> ids;
    for (const auto& shell : shells) {
        ok &= check(!shell.id.isEmpty() && !ids.contains(shell.id), "discovered shell IDs are unique");
        ok &= check(!shell.argv.isEmpty() && QFileInfo(shell.argv.first()).isExecutable(),
            "discovered programs are installed executables");
        ids.insert(shell.id);
    }
    if (ok) {
        std::cout << "Shell discovery checks passed; host offers " << shells.size() << " shells.\n";
    }
    return ok ? 0 : 1;
}
