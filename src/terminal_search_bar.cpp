#include "vnm_terminal/app_support/terminal_search_bar.h"

#include "vnm_terminal/app_support/app_shortcuts.h"
#include "vnm_terminal/app_support/qml_chrome.h"

#include "qml_component_error_string.h"

#include "vnm_terminal/app_support/terminal_search_model.h"

#include "vnm_qml_chrome/vnm_qml_chrome_runtime.h"

#include <vnm_font_namespace.h>

#include <QCoreApplication>
#include <QFont>
#include <QEvent>
#include <QGuiApplication>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalBlocker>
#include <QUrl>
#include <QVariant>

#include <utility>

// Search can be used without constructing the terminal's chrome or settings.
extern int qInitResources_qmlcache_vnm_terminal_app_support();

namespace vnm_terminal::terminal_app {

Terminal_search_bar::Terminal_search_bar(
    QQmlEngine& engine, QQuickWindow& window,
    QQuickItem& presentation, Terminal_search_model& model)
:
    QObject(nullptr)
{
    initialize(engine, window, presentation, model);
}

Terminal_search_bar::Terminal_search_bar(
    QQmlEngine& engine, QQuickWindow& window,
    QQuickItem& presentation, QQuickItem& viewport, Terminal_search_model& model)
:
    QObject(nullptr)
{
    initialize(engine, window, presentation, model, &viewport);
}

void Terminal_search_bar::initialize(
    QQmlEngine& engine, QQuickWindow& window,
    QQuickItem& presentation, Terminal_search_model& model, QQuickItem* viewport)
{
    m_window = &window;
    m_surface = &presentation;
    m_viewport = viewport;
    m_embedded_viewport = viewport != nullptr;
    m_model = &model;
    if (viewport != nullptr) {
        if (viewport->window() != &window) {
            m_error_string = QStringLiteral("terminal search viewport belongs to a different window");
            return;
        }
        observe_viewport();
        // Custom item transforms can change without an x/y signal. Observe
        // the existing scene update; this does not schedule another frame.
        connect(&window, &QQuickWindow::afterAnimating,
            this, &Terminal_search_bar::refresh_viewport_bounds);
    }
    m_context = std::make_unique<QQmlContext>(engine.rootContext());
    if (!vnm_init_qml_chrome_runtime(engine)) {
        m_error_string = QStringLiteral("failed to initialize vnm_qml_chrome runtime");
        return;
    }
    // The chevrons are Font Awesome 4 codepoints, so the bar registers that
    // face itself rather than naming a family and relying on some other library
    // in the process having registered one. Registration marks the family name,
    // and the marked name is what the QML component binds to: a hand-written copy
    // of it drifts from the binary, and a face the host has installed under the
    // unmarked name would merge with it.
    const vnm_fonts::Registered_font icon_font =
        vnm_fonts::register_shipped_font(vnm_fonts::Shipped_font::FONT_AWESOME_4);
    if (!icon_font.is_valid()) {
        m_error_string = icon_font.error;
        return;
    }
    m_icon_font_family = icon_font.family;

    m_context->setContextProperty(QStringLiteral("terminalSurface"), &presentation);
    m_context->setContextProperty(QStringLiteral("searchBar"), this);
    m_context->setContextProperty(QStringLiteral("terminalSearch"), &model);

    QQmlComponent component(&engine);
    qInitResources_qmlcache_vnm_terminal_app_support();
    component.loadUrl(
        QUrl(QStringLiteral("qrc:/vnm_terminal/terminal_search_bar.qml")));
    if (!component.isReady()) {
        m_error_string = detail::qml_component_error_string(component);
        return;
    }

    m_root_object.reset(component.create(m_context.get()));
    if (m_root_object == nullptr) {
        m_error_string = detail::qml_component_error_string(component);
        return;
    }

    m_root_item = qobject_cast<QQuickItem*>(m_root_object.get());
    if (m_root_item == nullptr) {
        m_error_string = QStringLiteral("terminal search QML root is not a QQuickItem");
        m_root_object.reset();
        return;
    }

    m_query_item = m_root_item->findChild<QQuickItem*>(
        QStringLiteral("terminal_search_query_input"));
    m_result_item = m_root_item->findChild<QQuickItem*>(
        QStringLiteral("terminal_search_result_text"));
    if (m_query_item == nullptr || m_result_item == nullptr) {
        m_error_string = QStringLiteral("terminal search QML is missing required text items");
        m_root_item = nullptr;
        m_root_object.reset();
        return;
    }

    m_root_item->setParentItem(viewport != nullptr ? viewport : window.contentItem());
    m_root_item->setZ(11000.0);
    QObject::connect(
        &model,
        &Terminal_search_model::changed,
        this,
        &Terminal_search_bar::result_text_changed);
    QObject::connect(
        &window,
        &QWindow::activeChanged,
        this,
        &Terminal_search_bar::chrome_palette_changed);
}

Terminal_search_bar::~Terminal_search_bar() = default;

void Terminal_search_bar::observe_viewport()
{
    for (const auto& connection : std::as_const(m_viewport_connections)) {
        disconnect(connection);
    }
    m_viewport_connections.clear();
    for (auto* item = m_viewport.data(); item != nullptr; item = item->parentItem()) {
        const auto refresh = [this] { refresh_viewport_bounds(); };
        m_viewport_connections.append(connect(item, &QQuickItem::xChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::yChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::widthChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::heightChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::scaleChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::rotationChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::transformOriginChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::clipChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::visibleChanged, this, refresh));
        m_viewport_connections.append(connect(item, &QQuickItem::parentChanged,
            this, [this] { observe_viewport(); }));
    }
    if (m_viewport != nullptr) {
        m_viewport_connections.append(connect(m_viewport, &QObject::destroyed, this, [this] {
            m_viewport.clear();
            refresh_viewport_bounds();
        }));
    }
    refresh_viewport_bounds();
}

void Terminal_search_bar::refresh_viewport_bounds()
{
    QRectF bounds;
    if (m_viewport != nullptr && m_window != nullptr && m_viewport->window() == m_window) {
        bounds = m_viewport->boundingRect();
        for (auto* item = m_viewport.data(); item != nullptr; item = item->parentItem()) {
            if (!item->isVisible()) {
                bounds = {};
                break;
            }
            if (item->clip() || item == m_window->contentItem()) {
                bounds = bounds.intersected(item->mapRectToItem(m_viewport, item->boundingRect()));
            }
        }
    }
    if (m_viewport_bounds == bounds) {
        return;
    }
    m_viewport_bounds = bounds;
    emit viewport_bounds_changed();
}

bool Terminal_search_bar::embedded_viewport() const
{
    return m_embedded_viewport;
}

QRectF Terminal_search_bar::viewport_bounds() const
{
    return m_viewport_bounds;
}

bool Terminal_search_bar::is_valid() const
{
    return
        m_root_item   != nullptr &&
        m_query_item  != nullptr &&
        m_result_item != nullptr;
}

bool Terminal_search_bar::is_visible() const
{
    return m_root_item != nullptr && m_root_item->isVisible();
}

QString Terminal_search_bar::error_string() const
{
    return m_error_string;
}

QString Terminal_search_bar::icon_font_family() const
{
    return m_icon_font_family;
}

QString Terminal_search_bar::result_text() const
{
    if (m_model == nullptr) {
        return {};
    }
    if (m_model->request_pending()) {
        return QStringLiteral("Updating...");
    }

    switch (m_model->result_state()) {
        case Terminal_search_model::Result_state::INACTIVE:
            return {};
        case Terminal_search_model::Result_state::SOURCE_UNAVAILABLE:
            return QStringLiteral("Unavailable");
        case Terminal_search_model::Result_state::SEARCHING:
            return QStringLiteral("Searching...");
        case Terminal_search_model::Result_state::NO_MATCH:
            return QStringLiteral("No matches");
        case Terminal_search_model::Result_state::MATCH:
            return QStringLiteral("%1 of %2")
                .arg(m_model->current_match())
                .arg(m_model->match_count());
        default:
            return {};
    }
}

bool Terminal_search_bar::chrome_active() const
{
    return m_window != nullptr && m_window->isActive();
}

QColor Terminal_search_bar::chrome_background_color() const
{
    return terminal_chrome_background_color(chrome_active());
}

QColor Terminal_search_bar::chrome_frame_edge_color() const
{
    return terminal_chrome_frame_edge_color(chrome_active());
}

QQuickItem* Terminal_search_bar::root_item() const
{
    return m_root_item;
}

void Terminal_search_bar::set_text_font_family(const QString& font_family)
{
    if (m_query_item == nullptr || m_result_item == nullptr) {
        return;
    }

    QFont query_font = m_query_item->property("font").value<QFont>();
    query_font.setFamily(font_family);
    m_query_item->setProperty("font", QVariant::fromValue(query_font));

    QFont result_font = m_result_item->property("font").value<QFont>();
    result_font.setFamily(font_family);
    m_result_item->setProperty("font", QVariant::fromValue(result_font));
}

bool Terminal_search_bar::focus_query()
{
    if (m_query_item == nullptr || m_query_item->hasActiveFocus()) {
        return false;
    }

    m_query_item->forceActiveFocus(Qt::OtherFocusReason);
    return m_query_item->hasActiveFocus();
}

void Terminal_search_bar::commit_text(const QString& text)
{
    if (m_query_item == nullptr) {
        return;
    }

    QInputMethodEvent event;
    event.setCommitString(text);
    QCoreApplication::sendEvent(m_query_item, &event);
}

void Terminal_search_bar::send_key_event(QKeyEvent& event)
{
    if (m_query_item != nullptr &&
        (event.type() == QEvent::KeyPress || event.type() == QEvent::KeyRelease))
    {
        QCoreApplication::sendEvent(m_query_item, &event);
    }
}

void Terminal_search_bar::send_key_press(
    int                   key,
    Qt::KeyboardModifiers modifiers,
    const QString&        text)
{
    QKeyEvent event(QEvent::KeyPress, key, modifiers, text);
    send_key_event(event);
}

void Terminal_search_bar::send_key_release(
    int                   key,
    Qt::KeyboardModifiers modifiers)
{
    QKeyEvent event(QEvent::KeyRelease, key, modifiers, QString{});
    send_key_event(event);
}

void Terminal_search_bar::show_search()
{
    if (m_root_item == nullptr || m_query_item == nullptr || m_surface == nullptr || m_model == nullptr) {
        return;
    }

    m_root_item->setProperty("query_text", m_model->query());
    if (!m_root_item->isVisible()) {
        m_root_item->setVisible(true);
        emit visibility_changed(true);
    }

    m_query_item->forceActiveFocus(Qt::ShortcutFocusReason);
    QMetaObject::invokeMethod(m_query_item, "selectAll");
}

void Terminal_search_bar::dismiss_search()
{
    if (m_root_item == nullptr) {
        return;
    }

    if (m_model != nullptr) {
        m_model->clear_search();
    }
    if (m_surface != nullptr) {
        m_surface->forceActiveFocus(Qt::ShortcutFocusReason);
    }
    if (m_root_item->isVisible()) {
        m_root_item->setVisible(false);
        emit visibility_changed(false);
    }
}

void Terminal_search_bar::restore_query()
{
    if (m_root_item && m_model) {
        m_root_item->setProperty("query_text", m_model->query());
    }
}

void Terminal_search_bar::retire_search()
{
    if (m_query_item != nullptr) {
        // Reset before focus leaves the old query. A native input method must
        // discard its composition rather than commit it into another target.
        const QSignalBlocker blocker(m_query_item);
        if (m_query_item->hasActiveFocus()) {
            QGuiApplication::inputMethod()->reset();
        }
        QInputMethodEvent reset;
        QCoreApplication::sendEvent(m_query_item, &reset);
        m_query_item->setFocus(false);
        m_query_item->setProperty("text", m_model != nullptr ? m_model->query() : QString{});
    }
    if (m_root_item && m_root_item->isVisible()) {
        m_root_item->setVisible(false);
        emit visibility_changed(false);
    }
}

bool Terminal_search_bar::apply_shortcut(int key, Qt::KeyboardModifiers modifiers)
{
    if (m_model == nullptr) {
        return false;
    }

    const Search_shortcut_action action = terminal_search_shortcut_action(
        key,
        modifiers,
        is_visible(),
        !m_model->query().isEmpty());
    apply_shortcut_action(action);
    return action != Search_shortcut_action::NONE;
}

void Terminal_search_bar::apply_shortcut_action(Search_shortcut_action action)
{
    switch (action) {
        case Search_shortcut_action::SHOW:
            show_search();
            return;
        case Search_shortcut_action::NEXT:
            if (m_model != nullptr) {
                m_model->search_next();
            }
            return;
        case Search_shortcut_action::PREVIOUS:
            if (m_model != nullptr) {
                m_model->search_previous();
            }
            return;
        case Search_shortcut_action::DISMISS:
            dismiss_search();
            return;
        case Search_shortcut_action::NONE:
        default:
            return;
    }
}

void Terminal_search_bar::install_shortcuts()
{
    if (m_window) {
        m_window->installEventFilter(this);
    }
}

bool Terminal_search_bar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_window || event->type() != QEvent::KeyPress || !m_window) {
        return false;
    }
    bool within_presentation = false;
    for (auto* item = m_window->activeFocusItem(); item; item = item->parentItem()) {
        if (item == m_surface || item == m_root_item) {
            within_presentation = true;
            break;
        }
    }
    if (!within_presentation) {
        return false;
    }
    const auto* key = static_cast<QKeyEvent*>(event);
    return apply_shortcut(key->key(), key->modifiers());
}

bool Terminal_search_bar::commit_visible_text(const QString& text)
{
    if (!is_visible()) {
        return false;
    }

    (void)focus_query();
    if (!text.isEmpty()) {
        commit_text(text);
    }
    return true;
}

bool Terminal_search_bar::send_visible_key_event(QKeyEvent& event)
{
    if (!is_visible()) {
        return false;
    }

    (void)focus_query();
    send_key_event(event);
    return true;
}

} // namespace vnm_terminal::terminal_app
