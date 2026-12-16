#include "ListDocument.h"
#include "platform/ListFiles.h"

#include <QHostAddress>
#include <QRegularExpression>

const QStringList ListDocument::names{
    "list-general-user.txt", "list-exclude-user.txt", "ipset-exclude-user.txt",
    "list-general.txt", "list-exclude.txt", "ipset-all.txt"
};

namespace {
const QByteArray bom = QByteArray::fromHex("efbbbf");

bool ipv4(const QString &address)
{
    const auto parts = address.split('.');
    if (parts.size() != 4)
        return false;
    for (const auto &part : parts) {
        bool ok;
        const int number = part.toInt(&ok);
        if (!ok || number < 0 || number > 255 || QString::number(number) != part)
            return false;
    }
    return true;
}

QString networkKey(const QString &token)
{
    const QString host = token.section('/', 0, 0);
    const bool v6 = host.contains(':');
    if (host.contains('%') || (!v6 && !ipv4(host))
        || (v6 && host.contains('.') && !ipv4(host.section(':', -1))))
        return {};
    QHostAddress address;
    if (!address.setAddress(host))
        return {};
    const int bits = v6 ? 128 : 32;
    int prefix = bits;
    if (token.contains('/')) {
        const auto suffix = token.mid(host.size() + 1);
        bool ok;
        prefix = suffix.toInt(&ok);
        if (!ok || prefix < 0 || prefix > bits || QString::number(prefix) != suffix)
            return {};
    }
    const auto subnet = QHostAddress::parseSubnet(host + "/" + QString::number(prefix));
    return subnet.first.isNull() ? QString() : subnet.first.toString() + "/" + QString::number(prefix);
}

QString domainKey(QString token)
{
    // Flowseal uses ^ for exact matches. Keep it distinct from a suffix rule.
    static const QRegularExpression domain(
        R"(^\^?(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z](?:[a-z0-9-]{0,61}[a-z0-9])?\z)");
    token = token.toLower();
    if (token.endsWith('.'))
        token.chop(1);
    if (token.size() > 253 + int(token.startsWith('^')) || !domain.match(token).hasMatch())
        return {};
    return token;
}
} // namespace

QString ListDocument::parse(const QByteArray &raw, bool ip)
{
    if (raw.size() > ListFiles::limit || raw.count('\n') + int(!raw.endsWith('\n')) > 250000)
        return "limit";
    if (!raw.isValidUtf8() || raw.contains('\0'))
        return "encoding";
    *this = {};
    bytes = raw;
    int start = raw.startsWith(bom) ? bom.size() : 0;
    while (start < raw.size()) {
        const int lf = raw.indexOf('\n', start);
        const int end = lf < 0 ? raw.size() : lf;
        const int next = lf < 0 ? end : end + 1;
        const int size = end - start - int(lf >= 0 && end > start && raw[end - 1] == '\r');
        if (size > 8192)
            return "limit";
        auto text = QString::fromUtf8(raw.constData() + start, size);
        if (text.contains('\r'))
            return "encoding";
        const auto token = text.section('#', 0, 0).trimmed();
        QString issue;
        if (!token.isEmpty()) {
            const auto key = ip ? networkKey(token) : domainKey(token);
            if (key.isEmpty())
                issue = ip ? "ip" : "domain";
            else if (keys.contains(key))
                issue = "duplicate";
            else
                keys.insert(key);
        }
        if (!issue.isEmpty())
            ++issues;
        lines.append({start, next - start, text, issue, token.isEmpty()});
        start = next;
    }
    return {};
}

QString ListDocument::append(QByteArray input, bool ip)
{
    errorLine = 0;
    if (input.startsWith(bom))
        input.remove(0, bom.size());
    if (input.trimmed().isEmpty())
        return "empty";
    if (bytes.size() + input.size() > ListFiles::limit)
        return "limit";
    ListDocument batch;
    if (auto error = batch.parse(input, ip); !error.isEmpty())
        return error;
    for (int i = 0; i < batch.lines.size(); ++i) {
        const auto &line = batch.lines[i];
        if (line.comment)
            continue;
        const auto token = line.text.section('#', 0, 0).trimmed();
        if (!line.issue.isEmpty() || keys.contains(ip ? networkKey(token) : domainKey(token))) {
            errorLine = i + 1;
            return line.issue.isEmpty() ? "duplicate" : line.issue;
        }
    }

    const auto eol = bytes.contains('\n') && !bytes.contains("\r\n") ? "\n" : "\r\n";
    input.replace("\r\n", "\n");
    if (eol[0] == '\r')
        input.replace("\n", "\r\n");
    QByteArray combined = bytes;
    if (!lines.isEmpty() && !combined.endsWith('\n'))
        combined += eol;
    combined += input;
    if (!combined.endsWith('\n'))
        combined += eol;
    ListDocument updated;
    if (auto error = updated.parse(combined, ip); !error.isEmpty())
        return error;
    *this = std::move(updated);
    return {};
}

void ListDocument::remove(int row, bool ip)
{
    auto updated = bytes;
    const auto &line = lines.at(row);
    updated.remove(line.start, line.length);
    parse(updated, ip);
}

bool ListDocument::canSave(int index) const
{
    // Inspection requires non-empty core files. A user inclusion list also
    // needs a domain, even if it already contains comments.
    return index == 1 || index == 2 || !keys.isEmpty();
}
