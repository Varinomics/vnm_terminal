#include "vnm_terminal/app_support/terminal_search_model.h"

#include <utility>

namespace vnm_terminal::terminal_app {

Terminal_search_model::Terminal_search_model(QObject* parent)
:
    QObject(parent)
{}
bool Terminal_search_model::available() const { return m_available; }
bool Terminal_search_model::request_pending() const { return m_request_pending; }
QString Terminal_search_model::query() const { return m_snapshot.query; }
bool Terminal_search_model::case_sensitive() const { return m_snapshot.case_sensitive; }
Terminal_search_model::Result_state Terminal_search_model::result_state() const
{
    return m_available ? m_snapshot.state : Result_state::SOURCE_UNAVAILABLE;
}
int Terminal_search_model::match_count() const { return m_snapshot.match_count; }
int Terminal_search_model::current_match() const { return m_snapshot.current_match; }
const Terminal_search_model::Snapshot& Terminal_search_model::snapshot() const { return m_snapshot; }

void Terminal_search_model::set_available(bool available)
{
    if (m_available != available) {
        m_available = available;
        emit changed();
    }
}

void Terminal_search_model::set_snapshot(Snapshot snapshot)
{
    if (m_snapshot != snapshot) {
        m_snapshot = std::move(snapshot);
        emit changed();
    }
}

void Terminal_search_model::set_request_pending(bool pending)
{
    if (m_request_pending != pending) {
        m_request_pending = pending;
        emit changed();
    }
}

void Terminal_search_model::set_search_query(QString query)
{
    if (m_available) {
        emit query_requested(std::move(query));
    }
}

void Terminal_search_model::set_search_case_sensitive(bool case_sensitive)
{
    if (m_available && !m_request_pending) {
        emit case_sensitive_requested(case_sensitive);
    }
}

void Terminal_search_model::clear_search()
{
    if (m_available) {
        emit clear_requested();
    }
}

void Terminal_search_model::search_next()
{
    if (m_available && !m_request_pending) {
        emit next_requested();
    }
}

void Terminal_search_model::search_previous()
{
    if (m_available && !m_request_pending) {
        emit previous_requested();
    }
}

} // namespace vnm_terminal::terminal_app
