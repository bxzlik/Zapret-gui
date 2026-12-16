#pragma once

#include "core/ProcessController.h"
#include <QVariantMap>

namespace Diagnostics {
struct System {
    QString bfe, driver, proxy;
    QStringList conflicts;
    bool servicesKnown = false;
    bool curl = false;
    bool ping = false;
};

enum class Outcome { Ok, Failed, Timeout, Unsupported, Blocked, ToolError, Cancelled };
enum class Protocol { Http, Tls12, Tls13, Ping };
struct Check {
    QString host;
    Protocol protocol;
    bool dpi;
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual System inspect() const = 0;
    virtual QByteArray suite(const std::atomic_bool &cancel) const = 0;
    virtual Outcome check(const Check &check, const std::atomic_bool &cancel) const = 0;
};

struct Plan {
    QString folder, fingerprint;
    QStringList strategies;
    bool dpi = false;
    QList<Check> checks;
    QString error;
};

struct Score {
    int index = 0;
    int ok = 0, failed = 0, unsupported = 0, blocked = 0, timeouts = 0;
    int ping = 0, pingFailed = 0;
    QString status;
    int completed() const { return ok + failed + unsupported + blocked + ping + pingFailed; }
    QVariantMap row(const QString &name) const;
};

QStringList dpiHosts(const QByteArray &data);
Outcome curlOutcome(int code, const QByteArray &metrics, bool dpi);
Plan prepare(Plan plan, const Backend &tools, const std::atomic_bool &cancel);
QString run(const Plan &plan, Run::Backend &engine, const Backend &tools, const std::atomic_bool &cancel,
            const std::function<void(Score)> &progress);
} // namespace Diagnostics
