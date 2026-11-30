// SPDX-License-Identifier: GPL-3.0-or-later
#include "listing.h"

#include <QCollator>
#include <QHash>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <numeric>
#include <unistd.h>

namespace {

Entry::Type type(mode_t mode)
{
    switch (mode & S_IFMT) {
    case S_IFREG: return Entry::File;
    case S_IFDIR: return Entry::Folder;
    case S_IFLNK: return Entry::Link;
    case S_IFIFO: return Entry::Pipe;
    case S_IFSOCK: return Entry::Socket;
    case S_IFCHR:
    case S_IFBLK: return Entry::Device;
    }
    return Entry::Unknown;
}

// Numbers get their length in front, so that 10 comes after 9.
QString key(const QByteArray &name)
{
    const QString text = Path::shown(name).toCaseFolded();
    QString out;
    for (qsizetype i = 0; i < text.size();) {
        if (text[i] < QLatin1Char('0') || text[i] > QLatin1Char('9')) {
            out += text[i++];
            continue;
        }
        qsizetype end = i;
        while (end < text.size() && text[end] >= QLatin1Char('0') && text[end] <= QLatin1Char('9'))
            ++end;
        while (i < end - 1 && text[i] == QLatin1Char('0'))
            ++i;
        out += QStringLiteral("%1").arg(end - i, 3, 10, QLatin1Char('0'));
        out += QStringView(text).mid(i, end - i);
        i = end;
    }
    return out;
}

}

Listing list(const QByteArray &path, std::atomic<int> *progress, const std::atomic<bool> *cancel, int most)
{
    Listing out;
    out.path = path;
    Path::Fd fd(open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK));
    struct stat st;
    if (!fd.valid() || fstat(fd.get(), &st) != 0) {
        out.problem = Path::problem(errno);
        return out;
    }
    out.device = st.st_dev;
    out.inode = st.st_ino;
    out.changedSeconds = st.st_mtim.tv_sec;
    out.changedNanoseconds = st.st_mtim.tv_nsec;

    // Without links in it, a link that leads upwards does not make the path longer and longer.
    char real[PATH_MAX];
    const ssize_t length = readlink(("/proc/self/fd/" + QByteArray::number(fd.get())).constData(), real, sizeof real - 1);
    struct stat same;
    if (length > 0 && real[0] == '/') {
        const QByteArray canonical(real, length);
        if (stat(canonical.constData(), &same) == 0 && same.st_dev == st.st_dev && same.st_ino == st.st_ino)
            out.path = canonical;
    }

    DIR *directory = fdopendir(fd.get());
    if (!directory) {
        out.problem = Path::problem(errno);
        return out;
    }
    const int self = fd.release();
    for (;;) {
        errno = 0;
        const struct dirent *d = readdir(directory);
        if (!d) {
            if (errno != 0 && out.entries.empty())
                out.problem = Path::problem(errno);
            break;
        }
        if (cancel && *cancel)
            break;
        const QByteArray name(d->d_name);
        if (name == "." || name == "..")
            continue;
        if (int(out.entries.size()) >= most) {
            out.more = true;
            break;
        }
        Entry entry;
        entry.name = name;
        if (fstatat(self, d->d_name, &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0) {
            if (errno == ENOENT)
                continue; // gone since
        } else {
            entry.type = type(st.st_mode);
            entry.link = S_ISLNK(st.st_mode);
            if (entry.link) {
                struct stat target;
                if (fstatat(self, d->d_name, &target, AT_NO_AUTOMOUNT) == 0) {
                    entry.type = type(target.st_mode);
                    st = target;
                }
            }
            entry.size = entry.type == Entry::File ? qint64(st.st_size) : 0;
            entry.modified = st.st_mtim.tv_sec;
        }
        out.entries.push_back(std::move(entry));
        if (progress)
            *progress = int(out.entries.size());
    }
    closedir(directory);
    return out;
}

std::vector<int> arrange(const std::vector<Entry> &entries, Order order, bool hidden, const std::atomic<bool> *cancel)
{
    std::vector<int> rows;
    rows.reserve(entries.size());
    for (int i = 0; i < int(entries.size()); ++i) {
        if (hidden || !entries[i].hidden())
            rows.push_back(i);
    }
    QCollator collator;
    std::vector<int> rank(entries.size());
    {
        std::vector<std::pair<QCollatorSortKey, int>> keys;
        keys.reserve(rows.size());
        for (const int i : rows) {
            if (cancel && *cancel)
                return {};
            keys.emplace_back(collator.sortKey(key(entries[i].name)), i);
        }
        std::sort(keys.begin(), keys.end(), [&entries](const auto &a, const auto &b) {
            const int c = a.first.compare(b.first);
            return c != 0 ? c < 0 : entries[a.second].name < entries[b.second].name;
        });
        for (int n = 0; n < int(keys.size()); ++n)
            rank[keys[n].second] = n;
    }
    std::sort(rows.begin(), rows.end(), [&](int a, int b) {
        const Entry &x = entries[a], &y = entries[b];
        if ((x.type == Entry::Folder) != (y.type == Entry::Folder))
            return x.type == Entry::Folder;
        if (order == Order::Newest && x.modified != y.modified)
            return x.modified > y.modified;
        if (order == Order::Largest && x.size != y.size)
            return x.size > y.size;
        return rank[a] < rank[b];
    });
    return rows;
}

bool isStale(const Listing &listing)
{
    struct stat st;
    if (stat(listing.path.constData(), &st) != 0)
        return listing.problem == Path::Problem::None;
    return listing.problem != Path::Problem::None || st.st_dev != listing.device || st.st_ino != listing.inode
        || st.st_mtim.tv_sec != listing.changedSeconds || st.st_mtim.tv_nsec != listing.changedNanoseconds;
}

QString symbol(const Entry &entry)
{
    switch (entry.type) {
    case Entry::Folder: return QStringLiteral("folder");
    case Entry::Link: return QStringLiteral("link");
    case Entry::Pipe:
    case Entry::Socket:
    case Entry::Device:
    case Entry::Unknown: return QStringLiteral("special");
    case Entry::File: break;
    }
    static const QHash<QByteArray, QString> known = [] {
        QHash<QByteArray, QString> out;
        const auto add = [&out](const char *list, const QString &word) {
            for (const QByteArray &e : QByteArray(list).split(' '))
                out.insert(e, word);
        };
        add("txt md log conf ini cfg json xml yaml yml csv qml js py sh c h cpp service desktop html css toml gpx rst",
            QStringLiteral("text"));
        add("png jpg jpeg gif webp svg bmp", QStringLiteral("picture"));
        add("mp3 ogg oga opus flac wav m4a aac wma mid amr", QStringLiteral("sound"));
        add("mp4 mkv webm avi mov m4v 3gp ogv mpg mpeg", QStringLiteral("film"));
        add("ipk deb rpm apk", QStringLiteral("package"));
        add("zip tar gz xz zst bz2 7z tgz", QStringLiteral("archive"));
        return out;
    }();
    const qsizetype dot = entry.name.lastIndexOf('.');
    return dot > 0 ? known.value(entry.name.mid(dot + 1).toLower(), QStringLiteral("file")) : QStringLiteral("file");
}
