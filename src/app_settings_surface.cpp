#include "vnm_terminal/app_support/app_settings.h"

#include <cmath>

namespace vnm_terminal::terminal_app {

Terminal_settings_snapshot terminal_settings_snapshot(
    const VNM_TerminalSurface& surface)
{
    Terminal_settings_snapshot snapshot;
    snapshot.color_scheme = surface.color_scheme();
    snapshot.font_family  = surface.font_family();
    snapshot.font_size    = surface.font_size();
    snapshot.font_advance_policy = surface.font_advance_policy_value();
    snapshot.text_renderer_mode = static_cast<int>(surface.text_renderer_mode());
    snapshot.lcd_subpixel_order = static_cast<int>(surface.lcd_subpixel_order());
    snapshot.invert_brightness = surface.invert_brightness();
    snapshot.row_timestamp_tooltip_enabled =
        surface.row_timestamp_tooltip_enabled();
    snapshot.scrollback_buffer_size_mib = surface.scrollback_buffer_size_mib();
    snapshot.copy_on_select = surface.copy_on_select();
    return snapshot;
}

void apply_terminal_settings_snapshot(
    const Terminal_settings_snapshot& snapshot,
    VNM_TerminalSurface&              surface)
{
    surface.set_color_scheme(snapshot.color_scheme);
    if (!snapshot.font_family.trimmed().isEmpty()) {
        surface.set_font_family(snapshot.font_family);
    }
    if (std::isfinite(snapshot.font_size) && snapshot.font_size > 0.0) {
        surface.set_font_size(snapshot.font_size);
    }
    const int minimum_policy =
        static_cast<int>(vnm_terminal::Font_advance_policy::ADJUST_FONT_SIZE);
    const int maximum_policy =
        static_cast<int>(vnm_terminal::Font_advance_policy::SNAP_ADVANCE_NEAREST);
    if (snapshot.font_advance_policy >= minimum_policy &&
        snapshot.font_advance_policy <= maximum_policy)
    {
        surface.set_font_advance_policy_value(snapshot.font_advance_policy);
    }

    const int minimum_renderer =
        static_cast<int>(VNM_TerminalSurface::Text_renderer_mode::AUTO);
    const int maximum_renderer =
        static_cast<int>(VNM_TerminalSurface::Text_renderer_mode::GLYPH);
    if (snapshot.text_renderer_mode >= minimum_renderer &&
        snapshot.text_renderer_mode <= maximum_renderer)
    {
        surface.set_text_renderer_mode(
            static_cast<VNM_TerminalSurface::Text_renderer_mode>(
                snapshot.text_renderer_mode));
    }

    const int minimum_subpixel =
        static_cast<int>(VNM_TerminalSurface::Lcd_subpixel_order::AUTO);
    const int maximum_subpixel =
        static_cast<int>(VNM_TerminalSurface::Lcd_subpixel_order::VBGR);
    if (snapshot.lcd_subpixel_order >= minimum_subpixel &&
        snapshot.lcd_subpixel_order <= maximum_subpixel)
    {
        surface.set_lcd_subpixel_order(
            static_cast<VNM_TerminalSurface::Lcd_subpixel_order>(
                snapshot.lcd_subpixel_order));
    }

    surface.set_invert_brightness(snapshot.invert_brightness);

    surface.set_row_timestamp_tooltip_enabled(
        snapshot.row_timestamp_tooltip_enabled);
    surface.set_copy_on_select(snapshot.copy_on_select);
    if (snapshot.scrollback_buffer_size_mib.has_value()) {
        surface.set_scrollback_buffer_size_mib(*snapshot.scrollback_buffer_size_mib);
    }
}

} // namespace vnm_terminal::terminal_app
