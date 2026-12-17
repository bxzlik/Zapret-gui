#include "FlowsealController.h"
#include "WatchPaths.h"
#include "zapret/Inspection.h"

#include <QDir>
#include <QNetworkReply>
#include <QtConcurrentRun>

FlowsealController::FlowsealController(const QString &hostsPath) : m_hostsPath(hostsPath)
{
    m_debounce.setInterval(300);
    m_debounce.setSingleShot(true);
    auto dirty = [this] { m_debounce.start(); };
    connect(&m_files, &QFileSystemWatcher::fileChanged, this, dirty);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this, dirty);
    connect(&m_debounce, &QTimer::timeout, this, [this] {
        if (!m_stage.isEmpty() || !m_preview.kind.isEmpty())
            m_pending = true;
        else if (!m_folder.isEmpty()) {
            const auto folder = m_folder;
            run("watch", [folder] { return Result{Flowseal::Settings::read(folder)}; });
        }
    });
}

void FlowsealController::open(const QString &folder, const QString &version)
{
    close();
    if (!releaseVersion(version) || folder.isEmpty()) {
        m_message = "unsupported";
        emit changed();
        return;
    }
    m_folder = QDir::fromNativeSeparators(folder);
    reload();
}

void FlowsealController::close()
{
    ++m_generation;
    if (m_reply)
        m_reply->abort();
    m_reply.clear();
    m_debounce.stop();
    m_pending = false;
    m_folder.clear();
    m_settings = {};
    m_preview = {};
    m_message.clear();
    m_latest.clear();
    m_stage.clear();
    watch();
    emit changed();
}

void FlowsealController::watch()
{
    if (m_folder.isEmpty()) {
        watchPaths(m_files, {});
        return;
    }
    QStringList names{m_folder, m_folder + "/utils", m_folder + "/lists", m_folder + "/bin"};
    for (auto it = m_settings.files.cbegin(); it != m_settings.files.cend(); ++it) {
        if (it.value())
            names << m_settings.root + it.key();
    }
    for (const auto &name : m_settings.candidates.keys())
        names << m_settings.root + "bin/" + name;
    watchPaths(m_files, names);
}

void FlowsealController::reload()
{
    if (!m_stage.isEmpty() || !m_preview.kind.isEmpty() || m_folder.isEmpty())
        return;
    const auto folder = m_folder;
    run("read", [folder] { return Result{Flowseal::Settings::read(folder)}; });
}

bool FlowsealController::ready() const
{
    return m_stage.isEmpty() && m_preview.kind.isEmpty() && !values().isEmpty();
}

QVariantMap FlowsealController::preview() const
{
    return {{"kind", m_preview.kind}, {"lines", m_preview.lines},
            {"count", m_preview.count}, {"skipped", m_preview.skipped}};
}

void FlowsealController::run(const QString &stage, std::function<Result()> job)
{
    // Let clicks through during a background read. A foreground action
    // supersedes that read and still checks its snapshot before writing.
    const bool background = stage == "watch";
    if (!background)
        m_stage = stage;
    auto *worker = new QFutureWatcher<Result>(this);
    connect(worker, &QFutureWatcher<Result>::finished, this, [this, worker, background, generation = ++m_generation] {
        worker->deleteLater();
        if (m_generation != generation)
            return;
        auto result = worker->result();
        if (background) {
            if (m_settings.files == result.settings.files && m_settings.candidates == result.settings.candidates
                && m_settings.error == result.settings.error) {
                watch();
                return;
            }
            result.message = "externalChange";
        }
        finish(std::move(result));
    });
    worker->setFuture(QtConcurrent::run(std::move(job)));
    if (!background)
        emit changed();
}

void FlowsealController::finish(Result result)
{
    if (!result.settings.root.isEmpty()) {
        m_settings = std::move(result.settings);
        if (!m_settings.error.isEmpty())
            result.message = m_settings.error;
        watch();
    }
    m_stage.clear();
    m_message = result.message;
    m_preview = std::move(result.preview);
    if (result.restart)
        emit saved();
    if (m_pending && m_preview.kind.isEmpty()) {
        m_pending = false;
        m_debounce.start();
    }
    emit changed();
}

void FlowsealController::change(const QString &key, int index, const QString &tcp, const QString &udp)
{
    if (!ready())
        return;
    run("save", [settings = m_settings, key, index, tcp, udp] {
        Result r;
        r.message = settings.change(key, index, tcp, udp);
        if (r.message.isEmpty()) {
            r.settings = Flowseal::Settings::read(settings.root.chopped(1));
            r.message = "saved";
            r.restart = key != "updates";
        }
        return r;
    });
}

void FlowsealController::request(const QString &kind)
{
    if (!ready())
        return;
    if (kind == "restore") {
        prepare(kind, {});
        return;
    }
    static const QMap<QString, QString> resources{{"version", "version.txt"}, {"ipset", "ipset-service.txt"},
                                                  {"hosts", "hosts"}};
    if (!resources.contains(kind))
        return;
    const int limit = kind == "version" ? 128 : kind == "hosts" ? 256 * 1024 : ListFiles::limit;
    QNetworkRequest req(QUrl("https://raw.githubusercontent.com/Flowseal/zapret-discord-youtube/refs/heads/main/.service/"
                             + resources[kind]));
    req.setTransferTimeout(20000);
    req.setMaximumRedirectsAllowed(0);
    req.setRawHeader("Accept-Encoding", "identity");
    req.setRawHeader("User-Agent", "ZapretGUI");
    auto *reply = m_network.get(req);
    m_reply = reply;
    m_stage = "download";
    reply->setReadBufferSize(65536);
    auto body = std::make_shared<QByteArray>();
    connect(reply, &QNetworkReply::readyRead, reply, [body, reply, limit] {
        body->append(reply->readAll());
        if (body->size() > limit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, body, kind, limit, generation = ++m_generation] {
        reply->deleteLater();
        if (generation != m_generation)
            return;
        m_reply.clear();
        Result result;
        if (body->size() > limit)
            result.message = "limit";
        else if (reply->error() == QNetworkReply::OperationCanceledError)
            result.message = "cancelled";
        else if (reply->error() != QNetworkReply::NoError
                 || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
            result.message = "network";
        else if (kind == "version")
            result.message = Flowseal::checkVersion(*body, flowsealVersion(m_settings.files.value("service.bat").value_or("")), m_latest);
        else {
            prepare(kind, *body);
            return;
        }
        finish(std::move(result));
    });
    emit changed();
}

void FlowsealController::prepare(const QString &kind, const QByteArray &body)
{
    run("prepare", [kind, body, settings = m_settings, path = m_hostsPath] {
        Result r;
        r.message = settings.verify();
        if (r.message.isEmpty()) {
            r.message = kind == "ipset" ? r.preview.prepareIPSet(settings, body)
                                       : r.preview.prepareHosts(path, body, kind == "restore");
        }
        if (!r.message.isEmpty())
            r.preview = {};
        return r;
    });
}

void FlowsealController::cancel()
{
    if (m_reply)
        m_reply->abort();
    else if (!m_preview.kind.isEmpty() && m_stage.isEmpty())
        finish({});
}

void FlowsealController::confirm()
{
    if (!m_stage.isEmpty() || m_preview.kind.isEmpty())
        return;
    const auto preview = std::exchange(m_preview, {});
    run("save", [settings = m_settings, preview] {
        Result r;
        r.message = settings.verify();
        if (r.message.isEmpty())
            r.message = preview.apply();
        if (r.message.isEmpty()) {
            r.message = "saved";
            if (preview.kind == "ipset") {
                r.settings = Flowseal::Settings::read(settings.root.chopped(1));
                r.restart = true;
            }
        }
        return r;
    });
}
