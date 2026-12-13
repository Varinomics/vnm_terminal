#include "vnm_terminal/app_support/terminal_settings_reconciler.h"

#include "terminal_settings_fields.h"

#include <QLatin1String>
#include <QScopedValueRollback>

#include <type_traits>
#include <utility>

namespace vnm_terminal::terminal_app {

namespace {

bool mode_specific_setting(const QString& key)
{
    return key == QStringLiteral("color_scheme") ||
        key == QStringLiteral("invert_brightness");
}

void apply_pending_change(
    Terminal_settings_snapshot& settings,
    const QString&              key,
    const QVariant&             value)
{
    if (key == QStringLiteral("scrollback_buffer_size_mib")) {
        settings.scrollback_buffer_size_mib = value.toInt();
        return;
    }
    bool matched = false;
    detail::for_each_terminal_setting_field([&](auto field) {
        if (key == QLatin1String(field.key)) {
            auto& target = settings.*field.member;
            target = value.value<std::remove_cvref_t<decltype(target)>>();
            matched = true;
        }
    });
    Q_ASSERT_X(matched, "Terminal_settings_reconciler", "unknown observed setting");
}

} // namespace

Terminal_settings_reconciler::Terminal_settings_reconciler(
    VNM_TerminalSurface& surface, bool dark_mode, Changed changed)
:
    QObject(&surface),
    m_surface(surface),
    m_changed(std::move(changed)),
    m_dark_mode(dark_mode)
{
    detail::for_each_terminal_setting_field([this](auto field) {
        if (field.changed == &VNM_TerminalSurface::copy_on_select_changed) {
            return;
        }
        QObject::connect(&m_surface, field.changed, this, [this, field] {
            if (!m_suppress_changes) {
                record_change(QLatin1String(field.key), QVariant::fromValue(field.read(m_surface)));
            }
        });
    });
    QObject::connect(
        &m_surface, &VNM_TerminalSurface::copy_on_select_changed,
        this, [this] {
            if (!m_suppress_changes) {
                m_copy_on_select_override = m_surface.copy_on_select();
            }
        });
    QObject::connect(
        &m_surface, &VNM_TerminalSurface::scrollback_buffer_size_mib_changed,
        this, [this] {
            if (!m_suppress_changes) {
                record_change(QStringLiteral("scrollback_buffer_size_mib"),
                    m_surface.scrollback_buffer_size_mib());
            }
        });
}

void Terminal_settings_reconciler::notify_font_family_selection(const QString& family)
{
    if (!m_suppress_changes && family == m_surface.font_family()) {
        record_change(QStringLiteral("font_family"), family);
    }
}

void Terminal_settings_reconciler::record_change(
    const QString& key, QVariant value)
{
    const quint64 sequence = ++m_sequence;
    m_pending.insert(key, {value, sequence, m_dark_mode});
    if (m_changed) {
        m_changed({key, std::move(value), sequence, m_dark_mode});
    }
}

Terminal_settings_snapshot Terminal_settings_reconciler::apply_manager_snapshot(
    Terminal_settings_snapshot settings,
    bool                       dark_mode,
    quint64                    acknowledged_change)
{
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it->sequence <= acknowledged_change) {
            it = m_pending.erase(it);
            continue;
        }
        if (!mode_specific_setting(it.key()) || it->dark_mode == dark_mode) {
            apply_pending_change(settings, it.key(), it->value);
        }
        ++it;
    }
    QScopedValueRollback suppress_changes(m_suppress_changes, true);
    m_dark_mode = dark_mode;
    if (m_copy_on_select_override.has_value()) {
        settings.copy_on_select = *m_copy_on_select_override;
    }
    apply_terminal_settings_snapshot(settings, m_surface);
    return settings;
}

} // namespace vnm_terminal::terminal_app
