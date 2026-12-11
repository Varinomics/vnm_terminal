#pragma once

#include <QObject>
#include <QString>

namespace vnm_terminal::terminal_app {

// Presentation of the terminal owner's search. Commands never search the
// visible canvas or replace the owner's retained history.
class Terminal_search_model final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool requestPending READ request_pending NOTIFY changed)
    Q_PROPERTY(QString searchQuery READ query NOTIFY changed)
    Q_PROPERTY(bool searchCaseSensitive READ case_sensitive WRITE set_search_case_sensitive NOTIFY changed)
    Q_PROPERTY(Result_state searchResultState READ result_state NOTIFY changed)
    Q_PROPERTY(int searchMatchCount READ match_count NOTIFY changed)
    Q_PROPERTY(int currentSearchMatch READ current_match NOTIFY changed)

public:
    enum class Result_state { INACTIVE, SOURCE_UNAVAILABLE, SEARCHING, NO_MATCH, MATCH };
    Q_ENUM(Result_state)

    struct Snapshot
    {
        QString query;
        bool case_sensitive = false;
        Result_state state = Result_state::INACTIVE;
        int match_count = 0;
        int current_match = 0;
        bool operator==(const Snapshot&) const = default;
    };

    explicit Terminal_search_model(QObject* parent = nullptr);
    bool available() const;
    bool request_pending() const;
    QString query() const;
    bool case_sensitive() const;
    Result_state result_state() const;
    int match_count() const;
    int current_match() const;
    const Snapshot& snapshot() const;
    void set_available(bool available);
    void set_request_pending(bool pending);
    void set_snapshot(Snapshot snapshot);

    Q_INVOKABLE void set_search_query(QString query);
    Q_INVOKABLE void set_search_case_sensitive(bool case_sensitive);
    Q_INVOKABLE void clear_search();
    Q_INVOKABLE void search_next();
    Q_INVOKABLE void search_previous();

signals:
    void changed();
    void query_requested(QString query);
    void case_sensitive_requested(bool case_sensitive);
    void clear_requested();
    void next_requested();
    void previous_requested();

private:
    Snapshot m_snapshot;
    bool m_available = false;
    bool m_request_pending = false;
};

} // namespace vnm_terminal::terminal_app
