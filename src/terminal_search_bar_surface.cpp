#include "vnm_terminal/app_support/terminal_search_bar.h"
#include "vnm_terminal/app_support/terminal_search_model.h"
#include "vnm_terminal/vnm_terminal_surface.h"

#include <QQmlContext>

namespace vnm_terminal::terminal_app {

Terminal_search_bar::Terminal_search_bar(
    QQmlEngine& engine, QQuickWindow& window, VNM_TerminalSurface& surface)
:
    QObject(nullptr),
    m_owned_model(std::make_unique<Terminal_search_model>())
{
    auto& model = *m_owned_model;
    const auto observe = [&surface, &model] {
        using State = Terminal_search_model::Result_state;
        State state = State::SOURCE_UNAVAILABLE;
        switch (surface.search_result_state()) {
            case VNM_TerminalSurface::Search_result_state::INACTIVE: state = State::INACTIVE; break;
            case VNM_TerminalSurface::Search_result_state::SOURCE_UNAVAILABLE: break;
            case VNM_TerminalSurface::Search_result_state::SEARCHING: state = State::SEARCHING; break;
            case VNM_TerminalSurface::Search_result_state::NO_MATCH: state = State::NO_MATCH; break;
            case VNM_TerminalSurface::Search_result_state::MATCH: state = State::MATCH; break;
            default: break;
        }
        model.set_snapshot({surface.search_query(), surface.search_case_sensitive(), state,
            surface.search_match_count(), surface.current_search_match()});
    };
    connect(&surface, &VNM_TerminalSurface::search_changed, &model, observe);
    connect(&surface, &QObject::destroyed, &model, [&model] { model.set_available(false); });
    connect(&model, &Terminal_search_model::query_requested, &surface, &VNM_TerminalSurface::set_search_query);
    connect(&model, &Terminal_search_model::case_sensitive_requested, &surface, &VNM_TerminalSurface::set_search_case_sensitive);
    connect(&model, &Terminal_search_model::clear_requested, &surface, &VNM_TerminalSurface::clear_search);
    connect(&model, &Terminal_search_model::next_requested, &surface, &VNM_TerminalSurface::search_next);
    connect(&model, &Terminal_search_model::previous_requested, &surface, &VNM_TerminalSurface::search_previous);
    observe();
    model.set_available(true);
    initialize(engine, window, surface, model);
}

} // namespace vnm_terminal::terminal_app
