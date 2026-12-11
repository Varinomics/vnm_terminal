#pragma once

#include <QQmlPropertyMap>
#include <QStringList>
#include <QVariantMap>

namespace vnm_terminal::terminal_app {

// Edits application-owned terminal preferences without starting a terminal.
// The owner applies requested deltas and refreshes this model from its canonical state.
class Terminal_settings_model final : public QQmlPropertyMap
{
    Q_OBJECT
    Q_PROPERTY(QStringList editableSettings READ editable_settings NOTIFY capabilities_changed)
    Q_PROPERTY(bool colorSchemeInheritanceAvailable READ color_scheme_inheritance_available NOTIFY capabilities_changed)
    Q_PROPERTY(bool colorSchemeInherited READ color_scheme_inherited NOTIFY inheritance_changed)

public:
    explicit Terminal_settings_model(QObject* parent = nullptr);

    void set_values(const QVariantMap& values);
    void set_editable_settings(QStringList keys);
    QStringList editable_settings() const;
    Q_INVOKABLE bool setting_editable(const QString& key) const;
    void set_color_scheme_inheritance(bool available, bool inherited);
    bool color_scheme_inheritance_available() const;
    bool color_scheme_inherited() const;
    Q_INVOKABLE void request_color_scheme_inheritance(bool inherited);

    Q_INVOKABLE QStringList available_color_schemes() const;
    Q_INVOKABLE QVariantMap color_scheme_preview(const QString& scheme_name) const;

public slots:
    void request_font_family(const QString& family);

signals:
    void changes_requested(const QVariantMap& changes);
    void color_scheme_inheritance_requested(bool inherited);
    void capabilities_changed();
    void inheritance_changed();

protected:
    QVariant updateValue(const QString& key, const QVariant& input) override;

private:
    QVariantMap m_values;
    QStringList m_editable_settings;
    bool m_color_scheme_inheritance_available = false;
    bool m_color_scheme_inherited = false;
};

} // namespace vnm_terminal::terminal_app
