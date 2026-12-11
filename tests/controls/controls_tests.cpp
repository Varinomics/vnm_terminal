#include <vnm_terminal/app_support/terminal_display_settings.h>
#include <vnm_terminal/app_support/terminal_search_bar.h>
#include <vnm_terminal/app_support/terminal_search_model.h>
#include <vnm_terminal/app_support/terminal_settings_model.h>
#include <vnm_terminal/vnm_terminal_canvas.h>

#include <QInputMethodEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace terminal = vnm_terminal::terminal_app;

class Controls_tests final : public QObject
{
    Q_OBJECT

private slots:
    void search_commands_wait_for_owner_state()
    {
        terminal::Terminal_search_model model;
        QSignalSpy query(&model, &terminal::Terminal_search_model::query_requested);
        QSignalSpy next(&model, &terminal::Terminal_search_model::next_requested);
        QSignalSpy previous(&model, &terminal::Terminal_search_model::previous_requested);
        QSignalSpy sensitive(&model, &terminal::Terminal_search_model::case_sensitive_requested);
        QSignalSpy clear(&model, &terminal::Terminal_search_model::clear_requested);
        model.set_search_query("not available");
        QVERIFY(query.isEmpty());
        const terminal::Terminal_search_model::Snapshot observed{
            "history", true, terminal::Terminal_search_model::Result_state::MATCH, 6, 2};
        model.set_snapshot(observed);
        model.set_available(true);
        model.set_search_query("new query");
        model.search_next();
        model.search_previous();
        model.set_search_case_sensitive(false);
        QCOMPARE(query.size(), 1);
        QCOMPARE(next.size(), 1);
        QCOMPARE(previous.size(), 1);
        QCOMPARE(sensitive.size(), 1);
        QVERIFY(model.snapshot() == observed);

        model.set_request_pending(true);
        model.search_next();
        model.search_previous();
        model.set_search_case_sensitive(false);
        model.set_search_query("newer query");
        model.clear_search();
        QCOMPARE(next.size(), 1);
        QCOMPARE(previous.size(), 1);
        QCOMPARE(sensitive.size(), 1);
        QCOMPARE(query.size(), 2);
        QCOMPARE(clear.size(), 1);
        QVERIFY(model.snapshot() == observed);
        model.set_available(false);
        model.clear_search();
        QCOMPARE(clear.size(), 1);
        QCOMPARE(model.result_state(), terminal::Terminal_search_model::Result_state::SOURCE_UNAVAILABLE);
    }

    void renderer_search_uses_native_query_and_retires_without_command()
    {
        QQmlEngine engine;
        QSignalSpy warnings(&engine, &QQmlEngine::warnings);
        QQuickWindow window;
        window.resize(600, 300);
        VNM_TerminalCanvas canvas(window.contentItem());
        canvas.setSize({600, 300});
        terminal::Terminal_search_model model;
        model.set_available(true);
        model.set_snapshot({"old", false, terminal::Terminal_search_model::Result_state::MATCH, 3, 1});
        terminal::Terminal_search_bar bar(engine, window, canvas, model);
        QVERIFY2(bar.is_valid(), qPrintable(bar.error_string()));
        QSignalSpy queries(&model, &terminal::Terminal_search_model::query_requested);
        QSignalSpy clears(&model, &terminal::Terminal_search_model::clear_requested);
        QSignalSpy next(&model, &terminal::Terminal_search_model::next_requested);
        bar.show_search();
        bar.commit_text(QString::fromUtf8("search \xe4\xb8\xad"));
        QCOMPARE(queries.size(), 1);
        QCOMPARE(queries.first().first().toString(), QString::fromUtf8("search \xe4\xb8\xad"));
        QCOMPARE(model.query(), QString("old"));
        bar.send_key_press(Qt::Key_Return, Qt::NoModifier);
        QCOMPARE(next.size(), 1);
        model.set_request_pending(true);
        bar.send_key_press(Qt::Key_Return, Qt::NoModifier);
        QCOMPARE(next.size(), 1);
        QCOMPARE(bar.result_text(), QString("Updating..."));
        bar.restore_query();
        QCOMPARE(queries.size(), 1);
        bar.retire_search();
        QVERIFY(!bar.is_visible());
        QVERIFY(clears.isEmpty());
        QVERIFY(!bar.commit_visible_text("hidden"));
        QCOMPARE(queries.size(), 1);
        QVERIFY(warnings.isEmpty());
    }

    void scoped_preferences_leave_existing_owner_store_unchanged()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings profile(directory.filePath("profile.ini"), QSettings::IniFormat);
        profile.beginGroup("existing_owner");
        profile.setValue("window/font_size", 19.0);
        terminal::Terminal_settings_snapshot defaults;
        defaults.font_size = 13;
        terminal::Terminal_display_settings local(true, &profile, defaults, "terminal_view");
        QCOMPARE(profile.group(), QString("existing_owner"));
        QCOMPARE(local.values().value("font_size").toDouble(), 13.0);
        QVERIFY(local.apply_changes({{"font_size", 23.0}, {"font_family", "monospace"}}, true));
        QCOMPARE(profile.group(), QString("existing_owner"));
        QCOMPARE(profile.value("window/font_size").toDouble(), 19.0);
        QCOMPARE(profile.value("terminal_view/window/font_size").toDouble(), 23.0);
        terminal::Terminal_display_settings restored(true, &profile, defaults, "terminal_view");
        QCOMPARE(restored.values().value("font_size").toDouble(), 23.0);
        QCOMPARE(restored.values().value("font_family").toString(), QString("monospace"));
        terminal::Terminal_display_settings native(true, &profile);
        QCOMPARE(profile.group(), QString("existing_owner"));
        QCOMPARE(native.values().value("font_size").toDouble(), 19.0);
        QVERIFY(native.apply_changes({{"font_size", 21.0}}, true));
        QCOMPARE(profile.group(), QString("existing_owner"));
        QCOMPARE(profile.value("window/font_size").toDouble(), 21.0);
        QCOMPARE(profile.value("terminal_view/window/font_size").toDouble(), 23.0);
    }

    void settings_capabilities_gate_owner_changes()
    {
        terminal::Terminal_settings_model model;
        QVERIFY(model.setting_editable("scrollback_buffer_size_mib"));
        model.set_editable_settings({"font_size"});
        QSignalSpy changes(&model, &terminal::Terminal_settings_model::changes_requested);
        QSignalSpy inheritance(&model, &terminal::Terminal_settings_model::color_scheme_inheritance_requested);
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("preferences", &model);
        const auto edit = [&](const QString& expression) {
            QQmlExpression command(engine.rootContext(), nullptr, expression);
            command.evaluate();
            return !command.hasError();
        };
        const auto old_history = model.value("scrollbackBufferSizeMiB");
        QVERIFY(edit("preferences.scrollbackBufferSizeMiB = 16"));
        QCOMPARE(model.value("scrollbackBufferSizeMiB"), old_history);
        model.request_font_family("not advertised");
        model.request_color_scheme_inheritance(false);
        QVERIFY(changes.isEmpty());
        QVERIFY(inheritance.isEmpty());
        QVERIFY(edit("preferences.fontSize = 24"));
        QCOMPARE(changes.size(), 1);
        QCOMPARE(changes.first().first().toMap(), QVariantMap({{"font_size", 24}}));
        model.set_color_scheme_inheritance(true, true);
        model.request_color_scheme_inheritance(false);
        QCOMPARE(inheritance.size(), 1);
        QVERIFY(model.color_scheme_inherited());
        model.set_color_scheme_inheritance(true, false);
        QVERIFY(!model.color_scheme_inherited());
    }
};

QTEST_MAIN(Controls_tests)
#include "controls_tests.moc"
