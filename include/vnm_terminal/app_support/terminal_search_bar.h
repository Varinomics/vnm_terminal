#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <Qt>

#include <memory>

class QKeyEvent;
class QQmlContext;
class QQmlEngine;
class QQuickItem;
class QQuickWindow;
class VNM_TerminalSurface;

namespace vnm_terminal::terminal_app {

enum class Search_shortcut_action;
class Terminal_search_model;

class Terminal_search_bar final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString resultText READ result_text NOTIFY result_text_changed)
    Q_PROPERTY(bool chromeActive READ chrome_active NOTIFY chrome_palette_changed)
    Q_PROPERTY(QColor chromeBackgroundColor
        READ chrome_background_color NOTIFY chrome_palette_changed)
    Q_PROPERTY(QColor chromeFrameEdgeColor
        READ chrome_frame_edge_color NOTIFY chrome_palette_changed)
    // The family the navigation chevrons are drawn in, as the font database
    // resolved it. The marked name is decided by vnm_fonts at registration and
    // is fixed for the life of the bar, so the QML reads it rather than naming
    // a face of its own.
    Q_PROPERTY(QString iconFontFamily READ icon_font_family CONSTANT)
    Q_PROPERTY(bool embeddedViewport READ embedded_viewport CONSTANT)
    Q_PROPERTY(QRectF viewportBounds READ viewport_bounds NOTIFY viewport_bounds_changed)

public:
    Terminal_search_bar(
        QQmlEngine&          engine,
        QQuickWindow&        window,
        VNM_TerminalSurface& surface);
    Terminal_search_bar(
        QQmlEngine& engine, QQuickWindow& window,
        QQuickItem& presentation, Terminal_search_model& model);
    // The viewport is the stationary visible area, outside a Flickable's
    // scrolling content item. The original overlay inherits its scene/clip.
    Terminal_search_bar(
        QQmlEngine& engine, QQuickWindow& window,
        QQuickItem& presentation, QQuickItem& viewport, Terminal_search_model& model);
    ~Terminal_search_bar() override;

    bool    is_valid() const;
    bool    is_visible() const;
    QString error_string() const;
    QString result_text() const;
    QString icon_font_family() const;
    bool    chrome_active() const;
    QColor  chrome_background_color() const;
    QColor  chrome_frame_edge_color() const;
    bool    embedded_viewport() const;
    QRectF  viewport_bounds() const;
    QQuickItem* root_item() const;

    void set_text_font_family(const QString& font_family);
    bool focus_query();
    void commit_text(const QString& text);
    // Synchronous delivery. Preserves the original key text, native metadata,
    // repetition and timestamp; the caller retains ownership of the event.
    void send_key_event(QKeyEvent& event);
    void send_key_press(
        int                   key,
        Qt::KeyboardModifiers modifiers,
        const QString&        text = {});
    void send_key_release(int key, Qt::KeyboardModifiers modifiers);
    void show_search();
    Q_INVOKABLE void dismiss_search();
    void restore_query();
    // Authority retirement hides this presentation without clearing another
    // owner's query or transferring keyboard focus to an inactive view.
    void retire_search();

    // Maps a key press through terminal_search_shortcut_action() against this
    // bar's visibility and the surface's query, then performs the action.
    // Returns whether the key press was a search shortcut.
    bool apply_shortcut(int key, Qt::KeyboardModifiers modifiers);
    void apply_shortcut_action(Search_shortcut_action action);
    // Renderer embeddings can install the same shortcuts without a native
    // Surface shortcut filter. Only this presentation and query take them.
    void install_shortcuts();

    // Input for the query while the bar is visible: focuses the query and
    // delivers the input to it. A hidden bar consumes nothing and returns
    // false, so the input stays with the terminal.
    bool commit_visible_text(const QString& text);
    bool send_visible_key_event(QKeyEvent& event);

signals:
    void visibility_changed(bool visible);
    void result_text_changed();
    void chrome_palette_changed();
    void viewport_bounds_changed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void initialize(QQmlEngine& engine, QQuickWindow& window,
        QQuickItem& presentation, Terminal_search_model& model, QQuickItem* viewport = nullptr);
    void observe_viewport();
    void refresh_viewport_bounds();

    QPointer<QQuickWindow>        m_window;
    QPointer<QQuickItem>           m_surface;
    QPointer<QQuickItem>           m_viewport;
    QList<QMetaObject::Connection> m_viewport_connections;
    QRectF                         m_viewport_bounds;
    bool                           m_embedded_viewport = false;
    QPointer<Terminal_search_model> m_model;
    std::unique_ptr<Terminal_search_model> m_owned_model;
    std::unique_ptr<QQmlContext>   m_context;
    std::unique_ptr<QObject>       m_root_object;
    QQuickItem*                    m_root_item = nullptr;
    QPointer<QQuickItem>           m_query_item;
    QPointer<QQuickItem>           m_result_item;
    QString                        m_icon_font_family;
    QString                        m_error_string;
};

} // namespace vnm_terminal::terminal_app
