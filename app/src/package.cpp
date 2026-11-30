// SPDX-License-Identifier: GPL-3.0-or-later
#include "package.h"
#include "path.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <unistd.h>
#include <zlib.h>

namespace Package {

namespace {

constexpr qint64 MostCompressed = 4 << 20;
constexpr qint64 MostUnpacked = 8 << 20;
constexpr qint64 MostControl = 64 << 10;
constexpr int MostMembers = 16;
constexpr int MostFields = 60;
constexpr int MostValue = 4000;

QByteArray readAt(int fd, qint64 offset, qint64 bytes)
{
    QByteArray out(bytes, Qt::Uninitialized);
    qint64 done = 0;
    while (done < bytes) {
        const ssize_t n = pread(fd, out.data() + done, size_t(bytes - done), off_t(offset + done));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return QByteArray();
        done += n;
    }
    return out;
}

QByteArray gunzip(const QByteArray &in)
{
    z_stream z = {};
    if (inflateInit2(&z, 15 + 16) != Z_OK)
        return QByteArray();
    z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
    z.avail_in = uInt(in.size());
    QByteArray out;
    char buffer[32768];
    int result = Z_OK;
    while (result == Z_OK && out.size() < MostUnpacked) {
        z.next_out = reinterpret_cast<Bytef *>(buffer);
        z.avail_out = sizeof buffer;
        result = inflate(&z, Z_NO_FLUSH);
        out.append(buffer, qsizetype(sizeof buffer - z.avail_out));
        if (z.avail_in == 0 && z.avail_out != 0)
            break;
    }
    inflateEnd(&z);
    return out;
}

// The number of an octal or decimal field, or -1
qint64 number(const char *field, int length, int base)
{
    qint64 value = 0;
    bool any = false;
    for (int i = 0; i < length; ++i) {
        const char c = field[i];
        if (c == ' ' || c == 0) {
            if (any)
                break;
            continue;
        }
        if (c < '0' || c >= '0' + base || value > (qint64(1) << 50))
            return -1;
        value = value * base + (c - '0');
        any = true;
    }
    return any ? value : -1;
}

QByteArray controlOf(const QByteArray &tar)
{
    qint64 at = 0;
    while (at + 512 <= tar.size()) {
        const char *header = tar.constData() + at;
        const QByteArray name(header, qsizetype(strnlen(header, 100)));
        const qint64 size = number(header + 124, 12, 8);
        if (size < 0 || name.isEmpty())
            return QByteArray();
        const char type = header[156];
        at += 512;
        if ((type == '0' || type == 0) && (name == "control" || name == "./control"))
            return size <= MostControl && at + size <= tar.size() ? tar.mid(at, size) : QByteArray();
        if (size > tar.size())
            return QByteArray();
        at += (size + 511) / 512 * 512;
    }
    return QByteArray();
}

}

QList<Field> parse(const QByteArray &control)
{
    QList<Field> fields;
    for (QByteArray line : control.split('\n')) {
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.isEmpty())
            continue;
        if (line.startsWith(' ') || line.startsWith('\t')) {
            if (!fields.isEmpty() && fields.last().value.size() < MostValue) {
                const QString more = Path::shown(line.trimmed().left(MostValue));
                fields.last().value += (fields.last().value.isEmpty() ? QString() : QStringLiteral("\n"))
                    + (more == QLatin1String(".") ? QString() : more);
            }
            continue;
        }
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0 || colon > 64)
            continue;
        if (fields.size() == MostFields)
            break;
        fields.append({Path::shown(line.left(colon)), Path::shown(line.mid(colon + 1).trimmed().left(MostValue))});
    }
    return fields;
}

Control read(int fd, qint64 size)
{
    Control out;
    out.problem = QStringLiteral("broken");
    if (readAt(fd, 0, qMin<qint64>(size, 8)) != "!<arch>\n")
        return out;
    qint64 at = 8;
    for (int i = 0; i < MostMembers && at + 60 <= size; ++i) {
        const QByteArray header = readAt(fd, at, 60);
        if (header.size() != 60 || header[58] != '`' || header[59] != '\n')
            return out;
        QByteArray name = header.left(16).trimmed();
        if (name.endsWith('/'))
            name.chop(1);
        const qint64 length = number(header.constData() + 48, 10, 10);
        at += 60;
        if (length < 0 || length > size - at)
            return out;
        if (name.startsWith("control.tar")) {
            if (name != "control.tar.gz") {
                out.problem = QStringLiteral("compression");
                return out;
            }
            if (length > MostCompressed)
                return out;
            out.fields = parse(controlOf(gunzip(readAt(fd, at, length))));
            if (!out.fields.isEmpty())
                out.problem.clear();
            return out;
        }
        at += length + length % 2;
    }
    return out;
}

}
