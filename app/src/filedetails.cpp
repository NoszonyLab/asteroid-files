// SPDX-License-Identifier: GPL-3.0-or-later
#include "filedetails.h"
#include "directory.h"
#include "jobs.h"
#include "package.h"
#include "textfile.h"

#include <QVariantMap>

#include <cerrno>
#include <climits>
#include <pwd.h>
#include <unistd.h>

namespace {

constexpr int HeadBytes = 4096;
constexpr int HexBytes = 128;
constexpr int HexRow = 8;

bool looksLikeText(const QByteArray &head)
{
    int mark = 0;
    const TextFile::Encoding encoding = TextFile::detect(head, &mark);
    if (encoding == TextFile::Encoding::Utf16LE || encoding == TextFile::Encoding::Utf16BE)
        return true;
    int odd = 0;
    for (const char c : head) {
        if (c == 0)
            return false;
        if (uchar(c) < 0x20 && c != '\n' && c != '\r' && c != '\t' && c != '\f' && c != 0x1b)
            ++odd;
    }
    return odd * 20 <= head.size();
}

}

QString FileDetails::recognize(const QByteArray &head, const QByteArray &name, QString *format)
{
    struct Magic
    {
        int at;
        QByteArray bytes;
        const char *kind;
        const char *format;
    };
    static const Magic magics[] = {
        {0, "\x89PNG\r\n\x1a\n", "picture", "PNG"},
        {0, "\xff\xd8\xff", "picture", "JPEG"},
        {0, "GIF87a", "picture", "GIF"},
        {0, "GIF89a", "picture", "GIF"},
        {8, "WEBP", "picture", "WebP"},
        {0, "BM", "bmp", "BMP"},
        {0, "!<arch>\ndebian-binary", "package", "IPK"},
        {0, "!<arch>\n", "data", "ar"},
        {0, "\x7f" "ELF", "data", "ELF"},
        {0, "\x1f\x8b", "data", "gzip"},
        {0, QByteArray("PK\x03\x04", 4), "data", "ZIP"},
        {0, "%PDF-", "data", "PDF"},
        {0, "\xfd" "7zXZ", "data", "xz"},
        {0, "\x28\xb5\x2f\xfd", "data", "zstd"},
        {0, "BZh", "data", "bzip2"},
        {0, "SQLite format 3", "data", "SQLite"},
        {257, "ustar", "data", "tar"},
        {0, "ID3", "media", "MP3"},
        {0, "\xff\xfb", "media", "MP3"},
        {0, "\xff\xf3", "media", "MP3"},
        {0, "\xff\xf1", "media", "AAC"},
        {0, "OggS", "media", "Ogg"},
        {0, "fLaC", "media", "FLAC"},
        {8, "WAVE", "media", "WAV"},
        {8, "AVI ", "media", "AVI"},
        {4, "ftyp", "media", "MP4"},
        {0, "\x1a\x45\xdf\xa3", "media", "Matroska"},
        {0, "MThd", "media", "MIDI"},
        {0, "#!AMR", "media", "AMR"},
    };
    for (const Magic &magic : magics) {
        if (head.mid(magic.at, magic.bytes.size()) != magic.bytes)
            continue;
        if (magic.at == 8 && !head.startsWith("RIFF"))
            continue;
        const QString kind = QString::fromLatin1(magic.kind);
        if (kind == QLatin1String("bmp")) {
            // Two letters are little: the header says its own length, too.
            if (head.size() < 18 || quint8(head[14]) < 12 || head[15] != 0 || head[16] != 0 || head[17] != 0)
                continue;
            *format = QStringLiteral("BMP");
            return QStringLiteral("picture");
        }
        *format = QString::fromLatin1(magic.format);
        return kind;
    }
    if (!looksLikeText(head))
        return QStringLiteral("data");
    const QByteArray text = head.trimmed().toLower();
    if (text.startsWith("<svg") || (name.toLower().endsWith(".svg") && text.contains("<svg"))) {
        *format = QStringLiteral("SVG");
        return QStringLiteral("picture");
    }
    return QStringLiteral("text");
}

FileDetails::FileDetails(QObject *parent)
    : QObject(parent)
{
}

FileDetails::Found FileDetails::look(const QByteArray &path)
{
    Found found;
    char buffer[PATH_MAX];
    const ssize_t length = readlink(path.constData(), buffer, sizeof buffer);
    if (length > 0)
        found.target = QByteArray(buffer, length);

    Path::Problem problem;
    const Path::Fd fd = Path::openRegular(path, &found.st, &problem);
    const mode_t mode = found.st.st_mode;
    found.known = mode != 0;
    if (found.known) {
        struct passwd entry, *result = nullptr;
        char names[4096];
        getpwuid_r(found.st.st_uid, &entry, names, sizeof names, &result);
        found.owner = result ? Path::shown(QByteArray(result->pw_name)) : QString::number(found.st.st_uid);
    }
    if (problem == Path::Problem::Special) {
        found.kind = S_ISDIR(mode) ? QStringLiteral("folder")
            : S_ISFIFO(mode)       ? QStringLiteral("pipe")
            : S_ISSOCK(mode)       ? QStringLiteral("socket")
                                   : QStringLiteral("device");
        return found;
    }
    if (!fd.valid()) {
        found.kind = Path::word(problem);
        return found;
    }
    QByteArray head(HeadBytes, Qt::Uninitialized);
    ssize_t n;
    do
        n = pread(fd.get(), head.data(), HeadBytes, 0);
    while (n < 0 && errno == EINTR);
    if (n < 0) {
        found.kind = Path::word(Path::problem(errno));
        return found;
    }
    head.truncate(n);
    if (head.isEmpty()) {
        found.kind = QStringLiteral("empty");
        return found;
    }
    found.kind = recognize(head, Path::name(path), &found.format);
    const QByteArray start = head.left(HexBytes);
    for (int i = 0; i < start.size(); i += HexRow)
        found.hex += QString::fromLatin1(start.mid(i, HexRow).toHex(' '));
    if (found.kind == QLatin1String("package")) {
        const Package::Control control = Package::read(fd.get(), found.st.st_size);
        found.packageProblem = control.problem;
        for (const Package::Field &field : control.fields)
            found.fields += QVariantMap{{QStringLiteral("name"), field.name}, {QStringLiteral("value"), field.value}};
    }
    return found;
}

void FileDetails::setHandle(const QString &handle)
{
    const QByteArray path = Path::raw(handle);
    if (path == m_path)
        return;
    m_path = path;
    m_found = Found();
    emit handleChanged();
    refresh();
}

void FileDetails::refresh()
{
    const quint64 generation = ++m_generation;
    const bool running = Jobs::run(this, [this, generation, path = m_path]() -> Jobs::Done {
        auto found = std::make_shared<Found>(look(path));
        return [this, generation, found] {
            if (generation != m_generation)
                return;
            m_found = *found;
            emit changed();
        };
    });
    if (!running) {
        m_found = Found();
        m_found.kind = QStringLiteral("busy");
        emit changed();
    }
}

QString FileDetails::size() const
{
    return m_found.known && S_ISREG(m_found.st.st_mode) ? Directory::size(m_found.st.st_size) : QString();
}

QString FileDetails::date() const
{
    return m_found.known ? Directory::date(m_found.st.st_mtim.tv_sec) : QString();
}

QString FileDetails::rights() const
{
    if (!m_found.known)
        return QString();
    QString out;
    static const char letters[] = "rwx";
    for (int i = 8; i >= 0; --i)
        out += m_found.st.st_mode & (1u << i) ? QLatin1Char(letters[(8 - i) % 3]) : QLatin1Char('-');
    return out;
}
