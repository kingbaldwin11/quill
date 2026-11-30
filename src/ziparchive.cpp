#include "ziparchive.h"

#include <QCoreApplication>
#include <QDateTime>
#include <zlib.h>

namespace {
// Office documents are small; anything claiming more than this is damaged or
// hostile (a zip bomb), so refuse it rather than allocate it.
constexpr qint64 MaxEntrySize = 256ll * 1024 * 1024;

quint16 u16(const QByteArray &data, qsizetype at) {
    return quint16(quint8(data[at])) | quint16(quint8(data[at + 1])) << 8;
}
quint32 u32(const QByteArray &data, qsizetype at) {
    return quint32(u16(data, at)) | quint32(u16(data, at + 2)) << 16;
}
void put16(QByteArray &out, quint16 v) {
    out.append(char(v & 0xff));
    out.append(char(v >> 8));
}
void put32(QByteArray &out, quint32 v) {
    put16(out, v & 0xffff);
    put16(out, v >> 16);
}

QString tr(const char *text) { return QCoreApplication::translate("Zip", text); }

bool inflateRaw(const char *data, qsizetype size, qsizetype expected, QByteArray *out) {
    out->resize(expected);
    if (expected == 0)
        return true;
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK)
        return false;
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data));
    stream.avail_in = uInt(size);
    stream.next_out = reinterpret_cast<Bytef *>(out->data());
    stream.avail_out = uInt(expected);
    const int result = inflate(&stream, Z_FINISH);
    const bool ok = result == Z_STREAM_END && qsizetype(stream.total_out) == expected;
    inflateEnd(&stream);
    return ok;
}

QByteArray deflateRaw(const QByteArray &data) {
    z_stream stream{};
    deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    QByteArray out;
    out.resize(qsizetype(deflateBound(&stream, uLong(data.size()))));
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = uInt(data.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    deflate(&stream, Z_FINISH);
    out.resize(qsizetype(stream.total_out));
    deflateEnd(&stream);
    return out;
}
} // namespace

bool Zip::read(const QByteArray &archive, QHash<QString, QByteArray> *files, QString *error) {
    // The end-of-central-directory record sits in the last 64 KiB + 22 bytes.
    qsizetype end = -1;
    for (qsizetype at = archive.size() - 22; at >= 0 && at >= archive.size() - 65557; --at)
        if (u32(archive, at) == 0x06054b50) {
            end = at;
            break;
        }
    if (end < 0) {
        *error = tr("The file is not a zip container, so it can't be an office document.");
        return false;
    }
    const int count = u16(archive, end + 10);
    qsizetype at = u32(archive, end + 16);
    for (int i = 0; i < count; ++i) {
        if (at + 46 > archive.size() || u32(archive, at) != 0x02014b50) {
            *error = tr("The document's zip directory is damaged.");
            return false;
        }
        const int method = u16(archive, at + 10);
        const qint64 compressed = u32(archive, at + 20), size = u32(archive, at + 24);
        const int nameLength = u16(archive, at + 28), extraLength = u16(archive, at + 30),
                  commentLength = u16(archive, at + 32);
        const qsizetype local = u32(archive, at + 42);
        const QString name = QString::fromUtf8(archive.mid(at + 46, nameLength));
        at += 46 + nameLength + extraLength + commentLength;

        if (name.endsWith('/'))
            continue;
        if (compressed == 0xffffffff || size == 0xffffffff || size > MaxEntrySize) {
            *error = tr("The document is too large or uses zip64, which isn't supported.");
            return false;
        }
        if (local + 30 > archive.size() || u32(archive, local) != 0x04034b50) {
            *error = tr("The document's zip entries are damaged.");
            return false;
        }
        const qsizetype data = local + 30 + u16(archive, local + 26) + u16(archive, local + 28);
        if (data + compressed > archive.size()) {
            *error = tr("The document is truncated.");
            return false;
        }
        QByteArray contents;
        if (method == 0) {
            contents = archive.mid(data, compressed);
        } else if (method == 8) {
            if (!inflateRaw(archive.constData() + data, compressed, size, &contents)) {
                *error = tr("Part of the document (%1) could not be decompressed.").arg(name);
                return false;
            }
        } else {
            *error = tr("The document uses an unsupported zip compression method.");
            return false;
        }
        files->insert(name, contents);
    }
    return true;
}

QByteArray Zip::write(const QList<Entry> &entries) {
    const QDateTime now = QDateTime::currentDateTime();
    const quint16 time = quint16(now.time().hour() << 11 | now.time().minute() << 5 | now.time().second() / 2);
    const quint16 date = quint16((qMax(now.date().year(), 1980) - 1980) << 9 | now.date().month() << 5 |
                                 now.date().day());
    QByteArray out, directory;
    for (const auto &entry : entries) {
        const QByteArray name = entry.name.toUtf8();
        const QByteArray data = entry.store ? entry.data : deflateRaw(entry.data);
        const quint32 crc = quint32(crc32(0, reinterpret_cast<const Bytef *>(entry.data.constData()),
                                          uInt(entry.data.size())));
        const quint32 offset = quint32(out.size());
        const quint16 method = entry.store ? 0 : 8;

        put32(out, 0x04034b50);
        put16(out, 20);
        put16(out, 1 << 11); // names are UTF-8
        put16(out, method);
        put16(out, time);
        put16(out, date);
        put32(out, crc);
        put32(out, quint32(data.size()));
        put32(out, quint32(entry.data.size()));
        put16(out, quint16(name.size()));
        put16(out, 0);
        out += name;
        out += data;

        put32(directory, 0x02014b50);
        put16(directory, 20);
        put16(directory, 20);
        put16(directory, 1 << 11);
        put16(directory, method);
        put16(directory, time);
        put16(directory, date);
        put32(directory, crc);
        put32(directory, quint32(data.size()));
        put32(directory, quint32(entry.data.size()));
        put16(directory, quint16(name.size()));
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0);
        put32(directory, 0);
        put32(directory, offset);
        directory += name;
    }
    const quint32 directoryOffset = quint32(out.size());
    out += directory;
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, quint16(entries.size()));
    put16(out, quint16(entries.size()));
    put32(out, quint32(directory.size()));
    put32(out, directoryOffset);
    put16(out, 0);
    return out;
}
