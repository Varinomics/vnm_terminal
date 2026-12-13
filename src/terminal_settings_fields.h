#pragma once

#include "vnm_terminal/app_support/app_settings.h"

#include <type_traits>

namespace vnm_terminal::terminal_app::detail {

// Controls that use only names and snapshot members do not link the native
// surface. Instantiate its operations only for native callers.
template<auto Member, auto Getter, auto Changed>
struct Terminal_setting_field
{
    const char* key;
    const char* property;

    static constexpr auto member  = Member;
    static constexpr auto changed = Changed;

    auto read(const VNM_TerminalSurface& surface) const
    {
        using Value = std::remove_cvref_t<decltype(Terminal_settings_snapshot{}.*Member)>;
        return Value((surface.*Getter)());
    }
};

template<typename Visitor>
void for_each_terminal_setting_field(Visitor&& visit)
{
    using Settings = Terminal_settings_snapshot;
    using Surface  = VNM_TerminalSurface;
    visit(Terminal_setting_field<
        &Settings::color_scheme, &Surface::color_scheme, &Surface::color_scheme_changed>{
            "color_scheme", "colorScheme"});
    visit(Terminal_setting_field<
        &Settings::font_family, &Surface::font_family, &Surface::font_family_changed>{
            "font_family", "fontFamily"});
    visit(Terminal_setting_field<
        &Settings::font_size, &Surface::font_size, &Surface::font_size_changed>{
            "font_size", "fontSize"});
    visit(Terminal_setting_field<
        &Settings::font_advance_policy, &Surface::font_advance_policy_value, &Surface::font_advance_policy_changed>{
            "font_advance_policy", "fontAdvancePolicy"});
    visit(Terminal_setting_field<
        &Settings::text_renderer_mode, &Surface::text_renderer_mode, &Surface::text_renderer_mode_changed>{
            "text_renderer_mode", "textRendererMode"});
    visit(Terminal_setting_field<
        &Settings::lcd_subpixel_order, &Surface::lcd_subpixel_order, &Surface::lcd_subpixel_order_changed>{
            "lcd_subpixel_order", "lcdSubpixelOrder"});
    visit(Terminal_setting_field<
        &Settings::invert_brightness, &Surface::invert_brightness, &Surface::invert_brightness_changed>{
            "invert_brightness", "invertBrightness"});
    visit(Terminal_setting_field<
        &Settings::row_timestamp_tooltip_enabled, &Surface::row_timestamp_tooltip_enabled,
        &Surface::row_timestamp_tooltip_enabled_changed>{
            "row_timestamp_tooltip_enabled", "rowTimestampTooltipEnabled"});
    visit(Terminal_setting_field<
        &Settings::copy_on_select, &Surface::copy_on_select, &Surface::copy_on_select_changed>{
            "copy_on_select", "copyOnSelect"});
}

} // namespace vnm_terminal::terminal_app::detail
