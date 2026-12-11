#include "vnm_terminal/app_support/app_shortcuts.h"

namespace vnm_terminal::terminal_app {

Search_shortcut_action terminal_search_shortcut_action(
    int                     key,
    Qt::KeyboardModifiers   modifiers,
    bool                    search_ui_visible,
    bool                    query_active)
{
    const Qt::KeyboardModifiers masked =
        modifiers &
        (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    const bool search_modifier = masked == Qt::ControlModifier
#if defined(Q_OS_MACOS)
        || masked == Qt::MetaModifier
#endif
        ;
    const bool reverse_search_modifier =
        masked == (Qt::ControlModifier | Qt::ShiftModifier)
#if defined(Q_OS_MACOS)
        || masked == (Qt::MetaModifier | Qt::ShiftModifier)
#endif
        ;

    if (key == Qt::Key_F && search_modifier) {
        return Search_shortcut_action::SHOW;
    }
    if (search_ui_visible && key == Qt::Key_Escape && masked == Qt::NoModifier) {
        return Search_shortcut_action::DISMISS;
    }
    if (!query_active) {
        return Search_shortcut_action::NONE;
    }
    if ((key == Qt::Key_F3 && masked == Qt::NoModifier) ||
        (key == Qt::Key_G && search_modifier))
    {
        return Search_shortcut_action::NEXT;
    }
    if ((key == Qt::Key_F3 && masked == Qt::ShiftModifier) ||
        (key == Qt::Key_G && reverse_search_modifier))
    {
        return Search_shortcut_action::PREVIOUS;
    }
    return Search_shortcut_action::NONE;
}

} // namespace vnm_terminal::terminal_app
