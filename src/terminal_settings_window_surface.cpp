#include "vnm_terminal/app_support/terminal_settings_window.h"
#include "vnm_terminal/vnm_terminal_surface.h"

namespace settings = vnm_terminal::terminal_app;

settings::Terminal_settings_window::Terminal_settings_window(
    QQmlEngine&                   engine,
    VNM_TerminalSurface&          surface,
    Terminal_settings_controller& controller,
    bool                          interaction_diagnostics_unlocked,
    QObject*                      parent)
:
    QObject(parent)
{
    initialize(engine, surface, controller, true, interaction_diagnostics_unlocked);
}
