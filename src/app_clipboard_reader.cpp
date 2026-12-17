#include "vnm_terminal/app_support/clipboard_reader.h"

#include "vnm_terminal/app_support/diagnostic_sink.h"

#include <QByteArray>
#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QStringDecoder>
#include <QThread>
#include <QTimer>
#include <QtGlobal>

#if defined(Q_OS_WIN)
#include <QElapsedTimer>
#include <QList>
#include <QMimeData>
#include <QScopeGuard>
#include <QUrl>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <fcntl.h>
#include <io.h>
#endif

#include <cstdio>
#include <optional>
#include <utility>

#if defined(Q_OS_WIN)
#include <cwchar>
#include <string>
#endif

namespace vnm_terminal::terminal_app {

namespace {

constexpr int k_clipboard_broker_timeout_ms = 2000;
constexpr qsizetype k_clipboard_broker_maximum_bytes = 8 * 1024 * 1024;
constexpr qsizetype k_clipboard_broker_maximum_error_bytes = 64 * 1024;
// Exit status of a broker that read no text but found an image on the clipboard.
constexpr int k_clipboard_broker_image_only_exit_code = 5;
#if defined(Q_OS_WIN)
// Half of the reader's deadline, which also covers starting the broker and
// returning its output.
constexpr int           k_clipboard_open_budget_ms = k_clipboard_broker_timeout_ms / 2;
constexpr unsigned long k_clipboard_open_retry_ms  = 10;
#endif

QString internal_clipboard_read_argument()
{
    return QStringLiteral("--vnm-terminal-internal-read-clipboard-text");
}

class Clipboard_broker_request final : public QObject
{
public:
    Clipboard_broker_request(
        QObject& context,
        QString program,
        QStringList arguments,
        qsizetype maximum_bytes,
        Clipboard_completion completion,
        Clipboard_image_only_handler image_only = {})
    :
        m_context(&context),
        m_process(this),
        m_deadline(this),
        m_maximum_bytes(maximum_bytes),
        m_completion(std::move(completion)),
        m_image_only(std::move(image_only))
    {
        Q_ASSERT(context.thread() == QThread::currentThread());
        Q_ASSERT(maximum_bytes > 0);
        Q_ASSERT(m_completion);

        m_process.setProgram(program);
        m_process.setArguments(arguments);
        m_process.setProcessChannelMode(QProcess::SeparateChannels);
        m_process.setStandardInputFile(QProcess::nullDevice());
        m_deadline.setSingleShot(true);
        m_deadline.setTimerType(Qt::PreciseTimer);

        connect(&context, &QObject::destroyed, this, &Clipboard_broker_request::cancel);
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
            this, &Clipboard_broker_request::cancel);
        connect(&m_process, &QProcess::started, this, [this] {
            if (m_settled) {
                m_process.kill();
            }
        });
        connect(&m_process, &QProcess::readyReadStandardOutput,
            this, &Clipboard_broker_request::read_output);
        connect(&m_process, &QProcess::readyReadStandardError,
            this, &Clipboard_broker_request::read_error_output);
        connect(&m_process, &QProcess::finished,
            this, &Clipboard_broker_request::process_finished);
        connect(&m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError) {
                finish(std::nullopt,
                    QStringLiteral("Clipboard broker failed: %1").arg(m_process.errorString()));
            });
        connect(&m_deadline, &QTimer::timeout, this, [this] {
            finish(std::nullopt, QStringLiteral("Clipboard broker timed out."));
        });

        // Queue startup so even FailedToStart cannot complete before the caller
        // has received and stored its cancellation handle.
        QTimer::singleShot(0, this, [this] {
            if (m_settled) {
                return;
            }
            m_deadline.start(k_clipboard_broker_timeout_ms);
            m_process.start(QIODevice::ReadOnly);
        });
    }

    void cancel()
    {
        Q_ASSERT(thread() == QThread::currentThread());
        m_settled = true;
        m_completion = {};
        m_image_only = {};
        m_deadline.stop();
        retire_process();
    }

private:
    ~Clipboard_broker_request() override
    {
        Q_ASSERT(m_process.state() == QProcess::NotRunning);
    }

    void retire_process()
    {
        if (m_process.state() == QProcess::NotRunning) {
            deleteLater();
            return;
        }

        // QProcess destruction waits for termination. Keep this parentless
        // request alive until finished, even if the surface has gone away.
        // At application exit kill still runs, but the OS may reclaim the
        // request because the event loop no longer delivers finished.
        m_process.closeReadChannel(QProcess::StandardOutput);
        m_process.closeReadChannel(QProcess::StandardError);
        m_process.kill();
    }

    void finish(std::optional<QString> text, QString error, bool image_only = false)
    {
        if (m_settled) {
            retire_process();
            return;
        }

        m_settled = true;
        m_deadline.stop();
        Clipboard_completion completion = std::move(m_completion);
        Clipboard_image_only_handler image_only_handler = std::move(m_image_only);
        retire_process();
        if (m_context) {
            completion(std::move(text));
        }
        // The completion may have destroyed the context.
        if (image_only && image_only_handler && m_context) {
            image_only_handler();
        }
        if (!error.isEmpty()) {
            write_diagnostic(Diagnostic_level::DEBUG_WARNING, error);
        }
    }

    bool read_channel(QProcess::ProcessChannel channel, QByteArray& output, qsizetype limit)
    {
        if (m_settled) {
            return false;
        }

        m_process.setReadChannel(channel);
        const qint64 available = m_process.bytesAvailable();
        if (available > limit - output.size()) {
            finish(std::nullopt, QStringLiteral("Clipboard broker output exceeds the size limit."));
            return false;
        }
        if (available > 0) {
            output += m_process.read(available);
        }
        return true;
    }

    void read_output()
    {
        (void)read_channel(QProcess::StandardOutput, m_output, m_maximum_bytes);
    }

    void read_error_output()
    {
        (void)read_channel(QProcess::StandardError, m_error_output, k_clipboard_broker_maximum_error_bytes);
    }

    void process_finished(int exit_code, QProcess::ExitStatus exit_status)
    {
        if (m_settled) {
            retire_process();
            return;
        }

        if (!read_channel(QProcess::StandardOutput, m_output, m_maximum_bytes)) {
            return;
        }
        if (!read_channel(QProcess::StandardError, m_error_output, k_clipboard_broker_maximum_error_bytes)) {
            return;
        }

        if (exit_status == QProcess::NormalExit &&
            exit_code == k_clipboard_broker_image_only_exit_code)
        {
            finish(QString{}, {}, true);
            return;
        }

        if (exit_status != QProcess::NormalExit || exit_code != 0) {
            finish(std::nullopt,
                QStringLiteral("Clipboard broker exited with status %1, code %2: %3")
                    .arg((int)exit_status)
                    .arg(exit_code)
                    .arg(QString::fromLocal8Bit(m_error_output)));
            return;
        }

        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
        QString text = decoder.decode(m_output);
        if (decoder.hasError()) {
            finish(std::nullopt, QStringLiteral("Clipboard broker returned invalid UTF-8."));
            return;
        }
        finish(std::move(text), {});
    }

    QPointer<QObject>            m_context;
    QProcess                     m_process;
    QTimer                       m_deadline;
    qsizetype                    m_maximum_bytes;
    Clipboard_completion         m_completion;
    Clipboard_image_only_handler m_image_only;
    QByteArray                   m_output;
    QByteArray                   m_error_output;
    bool                         m_settled = false;
};

#if !defined(Q_OS_WIN)
std::optional<QString> read_clipboard_text_directly()
{
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr) {
        write_diagnostic(
            Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("vnm_terminal: no application clipboard is available"));
        return std::nullopt;
    }

    return clipboard->text(QClipboard::Clipboard);
}
#endif

#if defined(Q_OS_WIN)
// Windows synthesizes the Unicode, ANSI and OEM text formats from one another,
// and DIB, DIBV5 and bitmap likewise, so one probe per family is enough. The
// clipboard itself is asked because Qt renders a file-drop entry as a `file:`
// URL, which screenshot tools place beside their image.
bool clipboard_holds_image_without_text()
{
    static const UINT png_format = RegisterClipboardFormatW(L"PNG");
    return !IsClipboardFormatAvailable(CF_UNICODETEXT) &&
        (IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(png_format));
}

// Clipboard listeners, such as Qt applications refreshing their paste actions,
// remote desktop and device sync agents and the clipboard history service,
// open the clipboard for a moment whenever it changes. OpenClipboard fails
// instead of waiting for them, and Windows reports no release, so retry.
bool open_clipboard()
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!OpenClipboard(nullptr)) {
        if (elapsed.hasExpired(k_clipboard_open_budget_ms)) {
            return false;
        }
        QThread::msleep(k_clipboard_open_retry_ms);
    }
    return true;
}

// Copies one format from the open clipboard. Nullopt means the clipboard owner
// did not supply data for a format it announced.
std::optional<QByteArray> open_clipboard_data(UINT format)
{
    const HANDLE memory = GetClipboardData(format);
    const void* data = memory ? GlobalLock(memory) : nullptr;
    if (data == nullptr) {
        return std::nullopt;
    }
    QByteArray bytes(static_cast<const char*>(data), static_cast<qsizetype>(GlobalSize(memory)));
    GlobalUnlock(memory);
    return bytes;
}

QString wide_string(const QByteArray& data)
{
    const auto* characters = reinterpret_cast<const wchar_t*>(data.constData());
    return QString::fromWCharArray(characters,
        static_cast<qsizetype>(wcsnlen(characters, static_cast<std::size_t>(data.size()) / sizeof(wchar_t))));
}

// Renders the open clipboard as QClipboard::text() does: Unicode text with
// CRLF line ends normalized, otherwise the URLs of a file list, otherwise an
// Internet shortcut address. Nullopt means the clipboard owner did not supply
// data for a format it announced.
std::optional<QString> read_open_clipboard_text()
{
    static const UINT wide_url_format = RegisterClipboardFormatW(L"UniformResourceLocatorW");
    static const UINT ansi_url_format = RegisterClipboardFormatW(L"UniformResourceLocator");
    if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        const std::optional<QByteArray> data = open_clipboard_data(CF_UNICODETEXT);
        if (!data.has_value()) {
            return std::nullopt;
        }
        QString text = wide_string(*data);
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        return text;
    }

    QList<QUrl> urls;
    if (IsClipboardFormatAvailable(CF_HDROP)) {
        const auto drop = static_cast<HDROP>(GetClipboardData(CF_HDROP));
        if (drop == nullptr) {
            return std::nullopt;
        }
        const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
        for (UINT index = 0; index < count; ++index) {
            std::wstring path(DragQueryFileW(drop, index, nullptr, 0) + 1, L'\0');
            const UINT length = DragQueryFileW(drop, index, path.data(), static_cast<UINT>(path.size()));
            urls.append(QUrl::fromLocalFile(QString::fromWCharArray(path.data(), length)));
        }
    }
    else
    if (IsClipboardFormatAvailable(wide_url_format)) {
        const std::optional<QByteArray> data = open_clipboard_data(wide_url_format);
        if (!data.has_value()) {
            return std::nullopt;
        }
        urls.append(QUrl(wide_string(*data)));
    }
    else
    if (IsClipboardFormatAvailable(ansi_url_format)) {
        const std::optional<QByteArray> data = open_clipboard_data(ansi_url_format);
        if (!data.has_value()) {
            return std::nullopt;
        }
        const qsizetype length = static_cast<qsizetype>(
            qstrnlen(data->constData(), static_cast<std::size_t>(data->size())));
        urls.append(QUrl(QString::fromLocal8Bit(data->constData(), length)));
    }
    else {
        return QString();
    }
    // QMimeData joins the URLs into text exactly as QClipboard does.
    QMimeData references;
    references.setUrls(urls);
    return references.text();
}

std::optional<QString> read_windows_clipboard_text(bool& image_only)
{
    // The format probe needs no open clipboard, so an image paste does not wait
    // for other applications to release it.
    image_only = clipboard_holds_image_without_text();
    if (image_only) {
        return QString();
    }
    if (!open_clipboard()) {
        write_diagnostic(
            Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("vnm_terminal: another application kept the clipboard open"));
        return std::nullopt;
    }
    const auto close_clipboard = qScopeGuard([] { CloseClipboard(); });
    // Repeat the probe while the clipboard is open, so that it and the text
    // describe the same contents.
    image_only = clipboard_holds_image_without_text();
    if (image_only) {
        return QString();
    }
    std::optional<QString> text = read_open_clipboard_text();
    if (!text.has_value()) {
        write_diagnostic(
            Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("vnm_terminal: the clipboard owner did not supply its announced text"));
    }
    return text;
}
#endif

bool set_standard_output_binary()
{
#if defined(Q_OS_WIN)
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
        write_diagnostic(
            Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("vnm_terminal: failed to switch clipboard broker stdout to binary mode"));
        return false;
    }
#endif
    return true;
}

} // namespace

bool clipboard_broker_mode_requested(const QStringList& arguments)
{
    return arguments.size() == 2 && arguments.at(1) == internal_clipboard_read_argument();
}

int run_clipboard_text_broker(int argc, char** argv)
{
    if (!set_standard_output_binary()) {
        return 3;
    }
#if defined(Q_OS_WIN)
    // Qt's clipboard gives up after a few attempts and then reports empty or
    // other-format text as success, so the Windows broker reads the clipboard
    // itself and needs no Qt application.
    static_cast<void>(argc);
    static_cast<void>(argv);
    bool image_only = false;
    const std::optional<QString> text = read_windows_clipboard_text(image_only);
    if (image_only) {
        return k_clipboard_broker_image_only_exit_code;
    }
#else
    QGuiApplication app(argc, argv);
    const std::optional<QString> text = read_clipboard_text_directly();
#endif
    if (!text.has_value()) {
        return 2;
    }

    if (text->size() > k_clipboard_broker_maximum_bytes) {
        write_diagnostic(Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("Clipboard text exceeds the broker size limit."));
        return 4;
    }
    const QByteArray bytes = text->toUtf8();
    if (bytes.size() > k_clipboard_broker_maximum_bytes) {
        write_diagnostic(Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("Clipboard text exceeds the broker size limit."));
        return 4;
    }
    if (!bytes.isEmpty()) {
        const std::size_t byte_count = static_cast<std::size_t>(bytes.size());
        const std::size_t written =
            std::fwrite(bytes.constData(), 1U, byte_count, stdout);
        if (written != byte_count) {
            write_diagnostic(
                Diagnostic_level::DEBUG_WARNING,
                QStringLiteral("vnm_terminal: failed to write clipboard broker output"));
            return 3;
        }
    }
    if (std::fflush(stdout) != 0) {
        write_diagnostic(
            Diagnostic_level::DEBUG_WARNING,
            QStringLiteral("vnm_terminal: failed to flush clipboard broker output"));
        return 3;
    }

    return 0;
}

Clipboard_cancel read_clipboard_text_with_broker(
    QObject*                      context,
    Clipboard_completion          completion,
    Clipboard_image_only_handler  image_only,
    QString                       broker_program)
{
    Q_ASSERT(context != nullptr);
    Q_ASSERT(context->thread() == QThread::currentThread());
    Q_ASSERT(completion);
#if defined(Q_OS_WIN)
    const QPointer<Clipboard_broker_request> request = new Clipboard_broker_request(
        *context,
        broker_program.isEmpty() ? QCoreApplication::applicationFilePath() : std::move(broker_program),
        {internal_clipboard_read_argument()},
        k_clipboard_broker_maximum_bytes,
        std::move(completion),
        std::move(image_only));
    return [request] {
        if (request) {
            request->cancel();
        }
    };
#else
    static_cast<void>(image_only);
    static_cast<void>(broker_program);
    const QPointer<QObject> request = new QObject(context);
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit,
        request.data(), [request] { delete request.data(); });
    QTimer::singleShot(0, request.data(), [request, completion = std::move(completion)]() mutable {
        std::optional<QString> text = read_clipboard_text_directly();
        if (!request) {
            return;
        }
        Clipboard_completion deliver = std::move(completion);
        delete request.data();
        deliver(std::move(text));
    });
    return [request] { delete request.data(); };
#endif
}

} // namespace vnm_terminal::terminal_app
