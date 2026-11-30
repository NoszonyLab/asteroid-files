// SPDX-License-Identifier: GPL-3.0-or-later
#include "path.h"

#include <QUrl>

#include <cerrno>
#include <fcntl.h>
#include <sys/vfs.h>
#include <unistd.h>

namespace Path {

QString handle(const QByteArray &path)
{
    return QString::fromLatin1(path.toPercentEncoding("/"));
}

QByteArray raw(const QString &handle)
{
    return QByteArray::fromPercentEncoding(handle.toLatin1());
}

namespace {

// The length of the valid UTF-8 sequence at the start, or 0
int sequence(const uchar *s, qsizetype left, char32_t *code)
{
    const uchar a = s[0];
    if (a < 0x80) {
        *code = a;
        return 1;
    }
    const int length = a >= 0xc2 && a < 0xe0 ? 2 : a >= 0xe0 && a < 0xf0 ? 3 : a >= 0xf0 && a < 0xf5 ? 4 : 0;
    if (length == 0 || length > left)
        return 0;
    char32_t c = a & (0xff >> (length + 1));
    for (int i = 1; i < length; ++i) {
        if ((s[i] & 0xc0) != 0x80)
            return 0;
        c = c << 6 | (s[i] & 0x3f);
    }
    if ((length == 3 && c < 0x800) || (length == 4 && c < 0x10000) || c > 0x10ffff || (c >= 0xd800 && c < 0xe000))
        return 0;
    *code = c;
    return length;
}

void append(QString &out, char32_t c, int &marks, bool text = false)
{
    if (text && (c == 0x200c || c == 0x200d || c == 0xad)) {
        out += QChar(ushort(c));
        return;
    }
    if (c < 0x20) {
        out += QChar(0x2400 + c);
        marks = 0;
        return;
    }
    if (c == 0x7f) {
        out += QChar(0x2421);
        marks = 0;
        return;
    }
    const auto category = QChar::category(c);
    switch (category) {
    case QChar::Other_Control:
    case QChar::Other_Format:
    case QChar::Other_Surrogate:
    case QChar::Other_NotAssigned:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        out += QChar(QChar::ReplacementCharacter);
        marks = 0;
        return;
    case QChar::Mark_Enclosing:
    case QChar::Mark_NonSpacing:
    case QChar::Mark_SpacingCombining:
        if (++marks > 3)
            return;
        break;
    default:
        marks = 0;
    }
    out += QChar::fromUcs4(c);
}

}

QString shown(const QByteArray &name)
{
    QString out;
    int marks = 0;
    const auto *s = reinterpret_cast<const uchar *>(name.constData());
    for (qsizetype i = 0; i < name.size();) {
        char32_t c;
        const int length = sequence(s + i, name.size() - i, &c);
        if (length == 0) {
            out += QStringLiteral("\\x%1").arg(s[i], 2, 16, QLatin1Char('0'));
            marks = 0;
            ++i;
        } else {
            append(out, c, marks);
            i += length;
        }
    }
    return out;
}

QString shownText(const QString &text)
{
    QString out;
    int marks = 0;
    const auto codes = text.toUcs4();
    for (const char32_t c : codes)
        append(out, c, marks, true);
    return out;
}

QByteArray name(const QByteArray &path)
{
    const qsizetype slash = path.lastIndexOf('/');
    return path.size() <= 1 ? path : path.mid(slash + 1);
}

QByteArray parent(const QByteArray &path)
{
    const qsizetype slash = path.lastIndexOf('/');
    return slash <= 0 ? QByteArray("/") : path.left(slash);
}

QByteArray join(const QByteArray &directory, const QByteArray &name)
{
    return directory.endsWith('/') ? directory + name : directory + '/' + name;
}

Problem problem(int error)
{
    switch (error) {
    case 0:
        return Problem::None;
    case ENOENT:
    case ESTALE:
    case ENODEV:
        return Problem::Gone;
    case EACCES:
    case EPERM:
        return Problem::Denied;
    case ELOOP:
        return Problem::Loop;
    case ENOTDIR:
        return Problem::NotDirectory;
    default:
        return Problem::Other;
    }
}

QString word(Problem problem)
{
    switch (problem) {
    case Problem::None: return QString();
    case Problem::Gone: return QStringLiteral("gone");
    case Problem::Denied: return QStringLiteral("denied");
    case Problem::Loop: return QStringLiteral("loop");
    case Problem::Special: return QStringLiteral("special");
    case Problem::Kernel: return QStringLiteral("kernel");
    case Problem::NotDirectory: return QStringLiteral("notDirectory");
    case Problem::Busy: return QStringLiteral("busy");
    case Problem::Other: break;
    }
    return QStringLiteral("other");
}

bool isKernel(int fd)
{
    struct statfs fs;
    if (fstatfs(fd, &fs) != 0)
        return true;
    switch (static_cast<quint32>(fs.f_type)) {
    case 0x9fa0: // proc
    case 0x62656572: // sysfs
    case 0x64626720: // debugfs
    case 0x74726163: // tracefs
    case 0x27e0eb: // cgroup
    case 0x63677270: // cgroup2
    case 0x62656570: // configfs
    case 0x73636673: // securityfs
    case 0xf97cff8c: // selinuxfs
    case 0x43415d53: // smackfs
    case 0xcafe4a11: // bpf
    case 0x6165676c: // pstore
    case 0xde5e81e4: // efivarfs
    case 0x42494e4d: // binfmt_misc
    case 0x6c6f6f70: // binderfs
    case 0x19800202: // mqueue
    case 0x1cd1: // devpts
    case 0xa647361: // functionfs
    case 0xaee71ee7: // gadgetfs
    case 0x65735543: // fusectl
    case 0x6e736673: // nsfs
    case 0x187: // autofs
        return true;
    }
    return false;
}

Fd &Fd::operator=(Fd &&other)
{
    if (this != &other) {
        reset();
        m_fd = other.release();
    }
    return *this;
}

int Fd::release()
{
    const int fd = m_fd;
    m_fd = -1;
    return fd;
}

void Fd::reset()
{
    if (m_fd >= 0)
        close(m_fd);
    m_fd = -1;
}

Fd openRegular(const QByteArray &path, struct stat *st, Problem *problem)
{
    // O_PATH only finds the file. The type is that of what is opened afterwards, whatever the name has become.
    const Fd found(open(path.constData(), O_PATH | O_CLOEXEC));
    if (!found.valid() || fstat(found.get(), st) != 0) {
        *problem = Path::problem(errno);
        return Fd();
    }
    if (!S_ISREG(st->st_mode)) {
        *problem = Problem::Special;
        return Fd();
    }
    if (isKernel(found.get())) {
        *problem = Problem::Kernel;
        return Fd();
    }
    const QByteArray self = "/proc/self/fd/" + QByteArray::number(found.get());
    Fd fd(open(self.constData(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY));
    *problem = fd.valid() ? Problem::None : Path::problem(errno);
    return fd;
}

}
