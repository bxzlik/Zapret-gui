#include "Flowseal.h"
#include "ListDocument.h"

#include <QCryptographicHash>
#include <QSet>

namespace {
const QByteArray begin = "# BEGIN Zapret GUI ";
const QByteArray end = "# END Zapret GUI";

QByteArray checksum(const QByteArray &body)
{
    return QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex();
}

struct Hosts {
    QByteArray before;
    QByteArray after;
    QByteArray body;
    QByteArray eol;

    bool parse(const QByteArray &file)
    {
        if (file.contains('\0') || file.count('\n') > 100000 || QByteArray(file).replace("\r\n", "").contains('\r'))
            return false;
        eol = file.contains('\n') && !file.contains("\r\n") ? "\n" : "\r\n";
        const int start = file.indexOf(begin);
        const int finish = file.indexOf(end);
        if (start < 0 && finish < 0) {
            before = file;
            return true;
        }
        if (start < 0 || finish < start || file.count(begin) != 1 || file.count(end) != 1
            || (start && file[start - 1] != '\n'))
            return false;
        const int first = file.indexOf('\n', start) + 1;
        if (first <= start || first >= finish || file[finish - 1] != '\n')
            return false;
        body = file.mid(first, finish - first);
        const auto header = file.mid(start + begin.size(), first - start - begin.size()).trimmed();
        const auto separator = file[first - 2] == '\r' ? QByteArray("\r\n") : QByteArray("\n");
        if (header != checksum(body) && header != "+" + checksum(body))
            return false;
        before = file.left(start);
        if (header.startsWith('+')) {
            if (!before.endsWith(separator))
                return false;
            before.chop(separator.size());
        }
        after = file.mid(finish + end.size());
        if (!after.startsWith(separator))
            return false;
        after.remove(0, separator.size());
        return true;
    }

    QByteArray merge(const QByteArray &next) const
    {
        const bool extra = !before.isEmpty() && !before.endsWith('\n');
        if (next.isEmpty())
            return before + (extra && !after.isEmpty() ? eol : QByteArray()) + after;
        return before + (extra ? eol : QByteArray()) + begin + (extra ? "+" : "")
               + checksum(next) + eol + next + end + eol + after;
    }

    QSet<QByteArray> existing() const
    {
        QSet<QByteArray> names;
        for (const auto &line : (before + "\n" + after).split('\n')) {
            const auto parts = line.first(line.indexOf('#') < 0 ? line.size() : line.indexOf('#')).simplified().split(' ');
            for (int i = 1; i < parts.size(); ++i) {
                auto host = parts[i].toLower();
                if (host.endsWith('.'))
                    host.chop(1);
                names.insert(host);
            }
        }
        return names;
    }
};
} // namespace

QString Flowseal::Preview::prepareHosts(const QString &hostsPath, const QByteArray &download, bool restore)
{
    path = hostsPath;
    if (auto error = ListFiles::read(path, original); !error.isEmpty())
        return error;
    if (!original)
        return "read";
    Hosts current;
    if (!current.parse(*original))
        return "hostsChanged";
    QByteArray input = download;
    if (restore) {
        ListFiles::Snapshot backup;
        if (auto error = ListFiles::read(path + ".zapretgui.bak", backup); !error.isEmpty())
            return error;
        if (!backup || current.body.isEmpty())
            return "noBackup";
        Hosts previous;
        if (!previous.parse(*backup))
            return "hostsChanged";
        input = previous.body;
    }
    if (input.size() > 256 * 1024 || input.count('\n') > 2048 || input.contains('\0'))
        return "invalidDownload";

    const auto existing = current.existing();
    QByteArray next;
    QSet<QByteArray> seen;
    for (const auto &line : input.split('\n')) {
        const auto entry = line.simplified().toLower();
        if (entry.isEmpty() || seen.contains(entry))
            continue;
        const auto pair = entry.split(' ');
        ListDocument ip, domain;
        if (pair.size() != 2 || entry.contains('#') || entry.contains('/') || entry.contains('^')
            || !ip.parse(pair[0], true).isEmpty() || ip.keys.isEmpty()
            || !domain.parse(pair[1], false).isEmpty() || domain.keys.isEmpty() || pair[1].endsWith('.'))
            return "invalidDownload";
        seen.insert(entry);
        if (existing.contains(pair[1])) {
            ++skipped;
            continue;
        }
        next += entry + current.eol;
        ++count;
    }
    if (!restore && seen.isEmpty())
        return "invalidDownload";
    replacement = current.merge(next);
    if (replacement.size() > ListFiles::limit)
        return "limit";
    if (replacement == original)
        return skipped ? "alreadySet" : "unchanged";
    for (const auto &line : current.body.split('\n')) {
        if (!line.isEmpty())
            lines << "-  " + QString::fromLatin1(line.trimmed());
    }
    for (const auto &line : next.split('\n')) {
        if (!line.isEmpty())
            lines << "+  " + QString::fromLatin1(line.trimmed());
    }
    kind = restore ? "restore" : "hosts";
    return {};
}
