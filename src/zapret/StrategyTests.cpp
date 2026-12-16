#include "StrategyTests.h"

#include "Inspection.h"
#include "platform/ListFiles.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaEnum>
#include <QRegularExpression>
#include <QSemaphore>
#include <mutex>
#include <thread>
#include <vector>

namespace Diagnostics {
Outcome curlOutcome(int code, const QByteArray &metrics, bool dpi)
{
    const auto fields = metrics.trimmed().split(' ');
    if (code < 0 || code == 2 || code == 23 || code == 26)
        return Outcome::ToolError;
    if (code == 4 || code == 35)
        return Outcome::Unsupported;
    if (code == 28) {
        if (dpi && fields.size() == 3 && fields[1].toLongLong() > 0 && fields[2] == "0")
            return Outcome::Blocked;
        return Outcome::Timeout;
    }
    if (code != 0)
        return Outcome::Failed;
    return fields.size() == 3 && fields[0].toInt() >= 100 && fields[0].toInt() <= 599
        ? Outcome::Ok : Outcome::ToolError;
}

QVariantMap Score::row(const QString &name) const
{
    return {{"name", name}, {"ok", ok}, {"failed", failed}, {"unsupported", unsupported},
            {"blocked", blocked}, {"timeouts", timeouts}, {"ping", ping}, {"pingFailed", pingFailed},
            {"status", status}, {"completed", completed()}};
}

QStringList dpiHosts(const QByteArray &data)
{
    if (data.size() > 65536)
        return {};
    const auto suite = QJsonDocument::fromJson(data).array();
    if (suite.size() > 64)
        return {};
    static const QRegularExpression dns(
        R"(^([a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z]{2,63}\z)");
    QStringList hosts;
    for (const auto &entry : suite) {
        const auto host = entry.toObject()["host"].toString().toLower();
        if (host.size() > 253 || !dns.match(host).hasMatch() || hosts.contains(host)
            || host.endsWith(".local") || host.endsWith(".localhost") || host.endsWith(".internal"))
            return {};
        hosts << host;
    }
    return hosts;
}

static QString verify(const Plan &plan, const std::atomic_bool &cancel)
{
    const auto release = inspectFolder(plan.folder, cancel);
    if (cancel)
        return "cancelled";
    if (!release.error.isEmpty() || release.version != "2.0.0" || release.executable != "bin/winws2.exe"
        || release.fingerprint != plan.fingerprint)
        return "changed";
    for (const auto &bat : plan.strategies) {
        if (!release.strategies.contains(bat) || !Run::Target{plan.folder, bat, release.executable}.valid())
            return "InvalidPath";
    }
    // Never switch IPSet or attempt to restore somebody else's backup.
    if (plan.dpi) {
        ListFiles::Snapshot data;
        if (!ListFiles::read(QDir(plan.folder).filePath("lists/ipset-all.txt"), data).isEmpty()
            || !data || !data->isEmpty())
            return "needAny";
    }
    return {};
}

Plan prepare(Plan plan, const Backend &tools, const std::atomic_bool &cancel)
{
    plan.error = verify(plan, cancel);
    if (!plan.error.isEmpty())
        return plan;
    const auto system = tools.inspect();
    if (!system.curl || (!plan.dpi && !system.ping)) {
        plan.error = "tools";
        return plan;
    }
    if (system.bfe == "stopped" || system.bfe == "missing") {
        plan.error = "noBfe";
        return plan;
    }
    // Use the stock 2.0.0 targets only. A selected folder cannot inject curl options or URLs.
    QStringList hosts{"discord.com", "gateway.discord.gg", "cdn.discordapp.com", "updates.discord.com",
                      "www.youtube.com", "youtu.be", "i.ytimg.com", "redirector.googlevideo.com",
                      "www.google.com", "www.gstatic.com", "www.cloudflare.com", "cdnjs.cloudflare.com"};
    if (plan.dpi) {
        hosts = dpiHosts(tools.suite(cancel));
        if (hosts.isEmpty())
            plan.error = "suiteError";
    }
    for (const auto &host : hosts) {
        for (auto protocol : {Protocol::Http, Protocol::Tls12, Protocol::Tls13})
            plan.checks.append({host, protocol, plan.dpi});
        if (!plan.dpi)
            plan.checks.append({host, Protocol::Ping, false});
    }
    if (!plan.dpi) {
        for (auto address : {"1.1.1.1", "1.0.0.1", "8.8.8.8", "8.8.4.4"})
            plan.checks.append({address, Protocol::Ping, false});
    }
    return plan;
}

static QString stateName(Run::State state)
{
    return QString::fromLatin1(QMetaEnum::fromType<Run::State>().valueToKey(int(state)));
}

// The engine monitors its own job independently of the bounded network workers.
static void measure(const Plan &plan, const Backend &tools, const std::atomic_bool &cancel,
                    std::atomic_bool &stop, Score &score, const std::function<void(Score)> &progress)
{
    std::atomic_int next{0};
    std::mutex lock;
    auto worker = [&] {
        while (!stop && !cancel) {
            const int index = next++;
            if (index >= plan.checks.size())
                break;
            const auto &check = plan.checks[index];
            const auto result = tools.check(check, stop);
            std::lock_guard guard(lock);
            if (stop || cancel)
                return;
            if (result == Outcome::ToolError || result == Outcome::Cancelled) {
                score.status = "tools";
                stop = true;
                return;
            }
            if (result == Outcome::Timeout)
                ++score.timeouts;
            if (check.protocol == Protocol::Ping)
                result == Outcome::Ok ? ++score.ping : ++score.pingFailed;
            else if (result == Outcome::Ok)
                ++score.ok;
            else if (result == Outcome::Unsupported)
                ++score.unsupported;
            else if (result == Outcome::Blocked)
                ++score.blocked;
            else
                ++score.failed;
            progress(score);
        }
    };
    QSemaphore finished;
    std::vector<std::jthread> workers;
    const int count = qMin(6, int(plan.checks.size()));
    for (int i = 0; i < count; ++i)
        workers.emplace_back([&] { worker(); finished.release(); });
    while (!finished.tryAcquire(count, 50)) {
        if (cancel)
            stop = true;
    }
}

QString run(const Plan &plan, Run::Backend &engine, const Backend &tools, const std::atomic_bool &cancel,
            const std::function<void(Score)> &progress)
{
    bool partial = false;
    for (int i = 0; i < plan.strategies.size(); ++i) {
        if (cancel)
            return "cancelled";
        const auto error = verify(plan, cancel);
        if (!error.isEmpty())
            return error;
        Score score{i};
        score.status = "Starting";
        progress(score);
        std::atomic_bool stop{false}, exited{false};
        QSemaphore ready;
        Run::State state{};
        std::jthread session([&] {
            state = engine.run({plan.folder, plan.strategies[i], "bin/winws2.exe", true}, stop,
                               [&] { ready.release(); });
            exited = stop = true;
        });
        while (!cancel && !exited && !ready.tryAcquire(1, 50)) {}
        if (!cancel && !exited) {
            score.status = "measuring";
            progress(score);
            measure(plan, tools, cancel, stop, score, progress);
        }
        stop = true;
        session.join();
        if (state == Run::State::StopFailed)
            score.status = "StopFailed";
        else if (cancel)
            score.status = "cancelled";
        else if (state != Run::State::Off)
            score.status = stateName(state);
        else if (score.status != "tools")
            score.status = score.completed() == plan.checks.size() ? "done" : "partial";
        progress(score);
        if (score.status != "done") {
            if (score.status != "EarlyExit" && score.status != "Timeout" && score.status != "UnexpectedExit"
                && score.status != "LaunchFailed" && score.status != "partial")
                return score.status;
            partial = true;
        }
    }
    return partial ? "partial" : "done";
}
} // namespace Diagnostics
