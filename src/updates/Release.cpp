#include "Release.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <miniz.h>

Release Release::parse(const QByteArray &json)
{
    const auto root = QJsonDocument::fromJson(json).object();
    const QString tag = root["tag_name"].toString();
    Release result;
    result.error = "release";
    result.version = tag.startsWith('v') ? tag.mid(1) : tag;
    if (!releaseVersion(result.version) || root["draft"].toBool())
        return result;
    const auto prefix = "https://github.com/Flowseal/zapret-discord-youtube/releases/download/" + tag + "/";
    for (const auto &entry : root["assets"].toArray()) {
        const auto asset = entry.toObject();
        const auto name = asset["name"].toString();
        if (name != "zapret-discord-youtube-" + tag + ".zip"
            && name != "zapret-discord-youtube-" + result.version + ".zip")
            continue;
        const auto url = prefix + name;
        if (asset["browser_download_url"].toString() != url)
            continue;
        result.size = asset["size"].toInteger();
        if (result.size <= 0 || result.size > maxSize) {
            result.error = "limit";
            return result;
        }
        const auto digest = asset["digest"].toString();
        if (!QRegularExpression("^sha256:[a-fA-F0-9]{64}\\z").match(digest).hasMatch()) {
            result.error = "digest";
            return result;
        }
        result.digest = QByteArray::fromHex(digest.mid(7).toLatin1());
        result.url = QUrl(url);
        result.error.clear();
        break;
    }
    return result;
}

static bool safeName(const QString &part)
{
    static const QRegularExpression device(
        R"(^(con|prn|aux|nul|com[0-9]|lpt[0-9]) *(?:\.|$))", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression allowed(R"(^[A-Za-z0-9 _().+-]+\z)");
    return allowed.match(part).hasMatch() && !part.endsWith('.') && !part.endsWith(' ')
        && !device.match(part).hasMatch();
}

struct Output
{
    QFile &file;
    const std::atomic_bool &cancelled;
    mz_uint64 size;
};

static size_t writeChunk(void *opaque, mz_uint64 offset, const void *data, size_t count)
{
    auto &out = *static_cast<Output *>(opaque);
    if (out.cancelled || offset > out.size || count > out.size - offset)
        return 0;
    return out.file.write(static_cast<const char *>(data), count) == qint64(count) ? count : 0;
}

// Read the trust anchor from the authenticated ZIP in memory. An unpacked
// directory, even one we just created, is never a source of trusted hashes.
QByteArray Release::verifiedDriver(const QByteArray &data) const
{
    if (!error.isEmpty() || !releaseVersion(version) || size <= 0 || size > maxSize
        || data.size() != size || QCryptographicHash::hash(data, QCryptographicHash::Sha256) != digest)
        return {};
    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, data.constData(), data.size(), 0))
        return {};
    const auto end = qScopeGuard([&] { mz_zip_reader_end(&zip); });
    const auto count = mz_zip_reader_get_num_files(&zip);
    if (!count || count > 2048)
        return {};
    QString prefix;
    bool manager = false;
    QByteArray hash;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, i, &stat))
            return {};
        const QByteArray raw(stat.m_filename);
        if (raw.size() > 200 || mz_zip_reader_get_filename(&zip, i, nullptr, 0) != raw.size() + 1)
            return {};
        const auto name = QString::fromLatin1(raw).replace('\\', '/').toLower();
        const bool script = name.section('/', -1) == "service.bat";
        const QString suffix = script ? "service.bat" : "bin/windivert.dll";
        if (name != suffix && !name.endsWith("/" + suffix))
            continue;
        const auto parent = name.chopped(suffix.size());
        const auto type = (stat.m_external_attr >> 16) & 0170000;
        if ((!parent.isEmpty() && !safeName(parent.chopped(1))) || ((manager || !hash.isEmpty()) && prefix != parent)
            || stat.m_is_directory || stat.m_is_encrypted || !stat.m_is_supported || (type && type != 0100000)
            || (stat.m_external_attr & 0x400) || !stat.m_uncomp_size
            || stat.m_uncomp_size > (script ? 1 : 8) * 1024 * 1024 || (script ? manager : !hash.isEmpty()))
            return {};
        prefix = parent;
        QByteArray contents(qsizetype(stat.m_uncomp_size), Qt::Uninitialized);
        if (!mz_zip_reader_extract_to_mem(&zip, i, contents.data(), contents.size(), 0))
            return {};
        if (script) {
            if (flowsealVersion(contents) != version || !compatibleManager(contents))
                return {};
            manager = true;
        } else {
            hash = QCryptographicHash::hash(contents, QCryptographicHash::Sha256);
        }
    }
    return manager ? hash : QByteArray();
}

Inspection Release::unpack(const QByteArray &data, const QString &base, const std::atomic_bool &cancelled) const
{
    if (cancelled)
        return Inspection::failure("cancelled");
    if (data.size() != size || QCryptographicHash::hash(data, QCryptographicHash::Sha256) != digest)
        return Inspection::failure("hash");

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, data.constData(), data.size(), 0))
        return Inspection::failure("archive");
    const auto end = qScopeGuard([&] { mz_zip_reader_end(&zip); });
    const auto count = mz_zip_reader_get_num_files(&zip);
    if (!count || count > 2048)
        return Inspection::failure("limit");
    if (base.isEmpty() || !QDir().mkpath(base))
        return Inspection::failure("write");
    auto staging = std::make_shared<QTemporaryDir>(base + "/Flowseal-XXXXXX");
    if (!staging->isValid())
        return Inspection::failure("write");

    QSet<QString> paths;
    mz_uint64 budget = 128 * 1024 * 1024;
    for (mz_uint i = 0; i < count; ++i) {
        if (cancelled)
            return Inspection::failure("cancelled");
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, i, &stat) || stat.m_is_encrypted || !stat.m_is_supported)
            return Inspection::failure("archive");
        const auto type = (stat.m_external_attr >> 16) & 0170000;
        if ((type && type != (stat.m_is_directory ? 0040000 : 0100000)) || (stat.m_external_attr & 0x400))
            return Inspection::failure("unsafe");
        const QByteArray raw(stat.m_filename);
        if (raw.size() > 200 || mz_zip_reader_get_filename(&zip, i, nullptr, 0) != raw.size() + 1)
            return Inspection::failure("unsafe");
        auto name = QString::fromLatin1(raw).replace('\\', '/');
        if (stat.m_is_directory && name.endsWith('/'))
            name.chop(1);
        const auto parts = name.split('/');
        if (parts.size() > 12 || paths.contains(name.toLower())
            || !std::all_of(parts.begin(), parts.end(), safeName))
            return Inspection::failure("unsafe");
        paths.insert(name.toLower());
        if (stat.m_uncomp_size > budget)
            return Inspection::failure("limit");
        budget -= stat.m_uncomp_size;

        // Only create plain directories and new files. Never restore links or attributes.
        QDir parent(staging->path());
        for (int j = 0; j < parts.size() - (stat.m_is_directory ? 0 : 1); ++j) {
            const QString dir = parent.filePath(parts[j]);
            if (!QFileInfo::exists(dir) && !parent.mkdir(parts[j]))
                return Inspection::failure("write");
            const QFileInfo info(dir);
            if (!info.isDir() || info.isSymLink() || info.isJunction())
                return Inspection::failure("unsafe");
            parent.setPath(dir);
        }
        if (stat.m_is_directory)
            continue;
        QFile file(parent.filePath(parts.last()));
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return Inspection::failure("write");
        Output output{file, cancelled, stat.m_uncomp_size};
        if (!mz_zip_reader_extract_to_callback(&zip, i, writeChunk, &output, 0)
            || file.pos() != qint64(stat.m_uncomp_size))
            return Inspection::failure(file.error() == QFile::NoError ? "archive" : "write");
        if (!file.flush())
            return Inspection::failure("write");
    }
    QDir root(staging->path());
    const auto children = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!root.exists("service.bat") && children.size() == 1)
        root.cd(children.first());
    auto result = inspectFolder(root.path(), cancelled);
    if (result.error.isEmpty())
        result.staging = staging;
    return result;
}
