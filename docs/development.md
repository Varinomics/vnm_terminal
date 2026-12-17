# Developing vnm_terminal

## Source builds

Builds require CMake 3.25 or newer, a C++20 compiler, and Qt 6.12 or newer.
Place `vnm_terminal_surface`, `vnm_qml_chrome`, and `vnm_fonts` beside this
repository, or set `VNM_TERMINAL_SURFACE_SOURCE_DIR`,
`VNM_QML_CHROME_SOURCE_DIR`, and `FETCHCONTENT_SOURCE_DIR_VNM_FONTS` for custom
locations. Without a local checkout, `vnm_fonts` is fetched from `master`.

The surface must provide the
`vnm_terminal_surface::vnm_terminal_surface` target. The chrome version
requirement is declared in
[`cmake/vnm_qml_chrome_dependency.cmake`](../cmake/vnm_qml_chrome_dependency.cmake).

On Linux or macOS, with Qt available through `CMAKE_PREFIX_PATH`:

```sh
queued-build --slots 1 -- cmake -S . -B build/development -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
queued-build --slots 4 -- cmake --build build/development --parallel 4
ctest --test-dir build/development --output-on-failure
```

For the Windows portable build, copy
[`build_config.bat.example`](../build_config.bat.example) to `build_config.bat`
and set the Qt, MinGW, and dependency paths, including the source-built ConPTY
runtime described in [the packaging instructions](releasing.md#local-packaging).
Then run:

```powershell
queued-build --slots 4 -- cmd.exe /d /c build_portable.bat
```

The executable and deployed Qt runtime form one launchable build artifact;
keep them together. See [AGENTS.md](../AGENTS.md) for repository toolchain rules
and [releasing.md](releasing.md) for distribution builds.

## Tests and diagnostics

Automated runs must not write the user's persisted settings. Defining
`VNM_TERMINAL_SETTINGS_NO_PERSIST` disables window and appearance persistence,
even if its value is `0` or empty. Remove it to restore persistence. The
offscreen Qt platform also disables persistence, and test registrations set
the variable themselves.

Transcript capture/replay is opt-in for local diagnostics through
`-DVNM_TERMINAL_ENABLE_TRANSCRIPT_CAPTURE_REPLAY=ON`. Distribution builds use
`-DVNM_TERMINAL_DISTRIBUTION_BUILD=ON` and reject transcript capture.

## Search and settings controls in a renderer host

An embedding that receives native terminal frames can use the original search
bar and settings window without constructing a terminal process. Provide the
owning `vnm_terminal_surface::vnm_terminal_surface_renderer`,
`vnm_qml_chrome::vnm_qml_chrome`, and `vnm::fonts` targets, then include
`cmake/vnm_terminal_controls.cmake`, call `vnm_terminal_add_controls()`, and link
`vnm_terminal::vnm_terminal_controls`. The function uses the shared `vnm_cmake`
QML helper and preserves the existing resource URLs and renderer defaults.

`Terminal_search_model` presents observed query/results and emits request
signals. Its host supplies authoritative search snapshots and handles those
signals through the terminal's existing full-history owner. Construct
`Terminal_search_bar` with the actual presentation item, its stationary visible
viewport, and this model. For a `Flickable`, pass the viewport item itself rather
than its scrolling `contentItem`. The existing overlay is parented under that
viewport; its placement follows the visible bounds after ancestor clipping and
stays fixed while terminal content scrolls. Install its scoped shortcuts when
the embedding does not already have a native Surface shortcut filter.
`retire_search()` resets active query composition and hides the retired
presentation without clearing another owner's query. The original Surface
constructor continues to use the same bar through an adapter to the Surface's
search methods and retains its native window placement.

`Terminal_settings_model::set_editable_settings()` restricts changes to the
capabilities the host can actually apply. The native default remains the full
settings set. A host that inherits remote colors may expose the model's color
inheritance choice only when semantic color references are available for every
displayed row. `Terminal_display_settings` can use a named group within the
host's existing `QSettings` store; the default empty group preserves the native
store layout. A local renderer preference does not authorize changing the
connected desktop's history or process settings.

The focused `tests/controls` CMake project exercises the shared controls, the
original native app-support suite, and the owning palette contract. Its source
overrides are the same as the full source build.

## Windows command-line arguments

The runtime and portable launcher parse the full Unicode command line with
Windows `CommandLineToArgvW`. Arguments after `--` preserve Unicode text,
empty strings, embedded quotes, and trailing backslashes. Native callers
should quote arguments for that parser; its doubled-quote handling differs
from the CRT in ambiguous forms such as `a"b"" c d`, which produces three
arguments (`ab"`, `c`, and `d`). The default `COMSPEC` path is also read as
Unicode and remains one executable-name argument, including spaces.

## QML runtime

Application QML and `VNM_Chrome` use embedded compiled QML units. Keep
`QT_QML_NO_CACHEGEN=OFF`; configure rejects disabling generation. Release
omits QML source text from resources, so rebuild the application and its QML
dependencies when changing Qt. QML debugging that disables compiled units
cannot load Release components without source fallback.

Before constructing Qt application or QML engine objects, the standalone
application sets `QML_DISK_CACHE=aot` and removes `QML_FORCE_DISK_CACHE` and
`QML_DISABLE_DISK_CACHE`. This uses embedded units without reading or writing
generated `.qmlc` disk caches. Child commands retain the caller's original
environment. Embedding hosts must apply this policy themselves; the libraries
do not modify their host's environment.

## Installed shell discovery

Link `vnm_terminal::vnm_terminal_default_shell` and include
`<vnm_terminal/shell_discovery.h>` to obtain the host's interactive shells.
`discover_shells(captured_environment)` returns stable IDs, display names,
shell families, separated argv, and shell-specific environment overrides.
Run discovery outside the GUI thread: Windows installation checks may start
bounded version probes. Keep the executable paths on the host; a remote menu
needs only the IDs and display names.

Windows discovery prefers stable PowerShell Core installations, falls back to
Windows PowerShell, and finds CMD and verified Git Bash installations. POSIX
discovery starts with the account shell and includes available shells from PATH
and `/etc/shells`, preserving invocation symlinks and macOS login-shell arguments.

`discover_shell_candidates()` shares this enumeration without starting native
version probes. Synchronous script-runner editors use its `search_path` scope
to honor the launcher's captured PATH without account-shell or OS fallbacks.
Resolve relative PATH entries against the selected launch directory first.
Remote hosts and automatic launcher catalogs use verified `discover_shells()`.

Hosts that only need shell discovery can add the `shells` subdirectory directly
without configuring the terminal application or its Qt Quick dependencies:

```cmake
add_subdirectory(path/to/vnm_terminal/shells terminal-shells)
target_link_libraries(host PRIVATE vnm_terminal::vnm_terminal_default_shell)
```

## Clipboard integration for hosted Windows terminals

Link `vnm_terminal::vnm_terminal_app_support`, include
`<vnm_terminal/app_support/clipboard_reader.h>`, and call
`install_hosted_clipboard_reader(surface)` when creating each terminal surface.
Deploy the `vnm_terminal_clipboard_broker` target beside the executable that
hosts the surface. The helper reads the clipboard through the Windows API and
loads only the Qt libraries it links, so it needs no Qt platform plugin or
`qt.conf`. Both the reader and helper build with
`VNM_TERMINAL_BUILD_STANDALONE_APP=OFF`.

Hosts with independently deployed Qt layouts must give their broker a distinct
output filename and pass its program path to `install_hosted_clipboard_reader`.
This keeps each host's broker and the Qt libraries it loads under its own
deployment ownership when the hosts share a runtime directory.

The helper reads the local clipboard outside the GUI process. Real text takes
precedence over an image; an image without a Windows text format sends Alt+V,
including when a screenshot tool also supplies a file reference. The receiving
CLI must support that image-paste shortcut. Cancelling a read or destroying the
surface suppresses its callbacks. Other platforms keep the ordinary Qt paste
path. The standalone application's existing self-dispatch remains unchanged.

Configure `VNM_TERMINAL_APP_SUPPORT_BUILD_TESTS=ON` to build the focused reader
tests without the standalone application. The Windows
`vnm_terminal_hosted_clipboard` test runs the deployed helper against the native
clipboard and exercises the installed reader through a terminal surface.

## Installed Codex launchers

`vnm-codex` and `vnm-codex-pet` run the corresponding installed Codex command
in the current terminal. They forward arguments and the working directory,
apply the SIXEL environment to Codex, and preserve the calling shell's
environment. The terminal does not change PATH or install shell functions.
Use the helper's full path when its directory is not on PATH.

| Distribution | Helper location |
| --- | --- |
| Windows installer or portable ZIP | `vnm-codex.cmd` / `vnm-codex.ps1` and their `vnm-codex-pet` counterparts beside `vnm_terminal.exe` |
| Linux DEB, RPM, or CMake install | `vnm-codex` and `vnm-codex-pet` in the installation's `bin` directory |
| Linux RUN installer | `/opt/vnm_terminal/bin/vnm-codex` and `/opt/vnm_terminal/bin/vnm-codex-pet` with the default installation directory |
| Linux AppImage | `usr/bin/vnm-codex` and `usr/bin/vnm-codex-pet` inside the mounted or extracted AppImage |
| macOS application bundle | `vnm_terminal.app/Contents/Resources/bin/vnm-codex` and `vnm_terminal.app/Contents/Resources/bin/vnm-codex-pet` |

Keep the adjacent `launch_codex.sh` or `launch_codex.ps1` with the launchers.
PowerShell uses the `.ps1` commands and supports Windows PowerShell 5.1 and
PowerShell 7. CMD uses `.cmd` commands with ordinary batch argument parsing
and command-length limits; quote prompts and paths containing metacharacters.

WSL and SSH start programs in another environment. Install and invoke the
scripts in the distribution or remote host where Codex runs. Local helpers do
not propagate there. Ordinary shells retain `TERM=xterm-256color`; no custom
terminal description is needed on the destination.

## Codex integration for embedding applications

Link `vnm_terminal::vnm_terminal_app_support` and include
[`<vnm_terminal/app_support/codex_command_environment.h>`](../include/vnm_terminal/app_support/codex_command_environment.h).
Call `prepare_codex_command()` on the final `Terminal_process_start_request`
before passing it to `VNM_TerminalSurface::start_terminal()`. The function
prepares a direct launch without creating files or retaining session state.
Other commands and their requests pass through unchanged.

For a verified Codex executable or interpreter invocation, pass
`Codex_invocation{argument_prefix_size}` to `prepare_codex_command()`. The prefix includes
the absolute executable and any fixed interpreter arguments: one for a native
Codex executable, or two for Node and its verified Codex entry point. On
Windows, the executable must be native. The adapter inserts Codex options
after that prefix and preserves the remaining arguments. Without an explicit
invocation, it detects `codex` and `codex-pet` by executable name.

The adapter selects `terminal_identity = "vnm-terminal-sixel"` for Codex,
clears inherited terminal-detection hints in the request, and passes
`-c 'shell_environment_policy.set.TERM="xterm-256color"'` for commands run
through Codex's shell tools. Codex environment allowlists or later command-line
overrides can change that result. It does not configure external MCP servers.
Multiplexer graphics restrictions still apply.

The ordinary backend starts the installed program with this scoped identity.
Native executables and verified native interpreter prefixes retain their
argument arrays. PATH and the parent environment remain unchanged, and ordinary
shell launches retain `xterm-256color`. Applications that offer the explicit
`vnm-codex` shell commands must also deploy the installed launchers.

On Windows, named commands are resolved against the request's PATH. Installed
PowerShell entry points use PowerShell 7 when it is on PATH, otherwise Windows
PowerShell 5.1. Installed `.cmd` and `.bat` entry points use `cmd.exe` and its
batch quoting rules. Line breaks in batch arguments are rejected because
`cmd.exe` cannot preserve them. These interpreters run the installed scripts
directly; native Codex executables and verified Node entry points do not require
a shell. A missing command or required interpreter is reported as a launch error.
