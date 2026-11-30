// SPDX-License-Identifier: GPL-3.0-or-later
#include "changes.h"
#include "places.h"

#include <QRandomGenerator>
#include <QScopeGuard>

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <linux/fs.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace Changes {

namespace {

Result word(int error)
{
    switch (error) {
    case 0: return QString();
    case ENOENT: return QStringLiteral("gone");
    case EACCES:
    case EPERM:
    case EROFS: return QStringLiteral("denied");
    case EEXIST:
    case ENOTEMPTY: return QStringLiteral("exists");
    case ENOSPC:
    case EDQUOT: return QStringLiteral("full");
    case ENAMETOOLONG:
    case EINVAL: return QStringLiteral("name");
    }
    return QStringLiteral("other");
}

Path::Fd openFolder(int at, const char *name)
{
    return Path::Fd(openat(at, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
}

// Where an open folder is now
QByteArray where(int fd)
{
    char buffer[PATH_MAX];
    const ssize_t n = readlink(("/proc/self/fd/" + QByteArray::number(fd)).constData(), buffer, sizeof buffer);
    return n > 0 && n < ssize_t(sizeof buffer) ? QByteArray(buffer, n) : QByteArray();
}

QByteArray canonical(const QByteArray &path)
{
    char buffer[PATH_MAX];
    return realpath(path.constData(), buffer) ? QByteArray(buffer) : QByteArray();
}

bool below(const QByteArray &path, const QByteArray &root)
{
    return path == root || path.startsWith(root + '/');
}

QList<QByteArray> roots()
{
    QList<QByteArray> out;
    for (const QByteArray &root : {Places::home(), QByteArray("/tmp"), QByteArray("/cache"), QByteArray("/media"),
                                   QByteArray("/run/media"), QByteArray("/mnt")}) {
        const QByteArray real = canonical(root);
        if (real.size() > 1)
            out += real;
    }
    return out;
}

// The folder something is in, open, if it is a place; the name is what is left.
Path::Fd openParent(const QByteArray &path, Result *problem)
{
    const QByteArray name = Path::name(path);
    if (name.isEmpty() || name == "/" || name == "." || name == "..") {
        *problem = QStringLiteral("place");
        return Path::Fd();
    }
    Path::Fd fd(open(Path::parent(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK));
    if (!fd.valid()) {
        *problem = word(errno);
        return fd;
    }
    const QByteArray folder = where(fd.get());
    bool place = isPlace(folder);
    const auto list = roots();
    for (const QByteArray &root : list)
        place = place && !below(root, Path::join(folder, name));
    if (!place) {
        *problem = QStringLiteral("place");
        return Path::Fd();
    }
    return fd;
}

Path::Fd openPlace(const QByteArray &folder, Result *problem)
{
    Path::Fd fd(open(folder.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK));
    if (!fd.valid()) {
        *problem = word(errno);
        return fd;
    }
    if (!isPlace(where(fd.get()))) {
        *problem = QStringLiteral("place");
        return Path::Fd();
    }
    return fd;
}

// The names in a folder. Read before anything in it is changed.
Result names(int folder, QList<QByteArray> *out)
{
    Path::Fd copy(openat(folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    DIR *directory = copy.valid() ? fdopendir(copy.get()) : nullptr;
    if (!directory)
        return word(errno);
    copy.release();
    const auto guard = qScopeGuard([directory] { closedir(directory); });
    for (;;) {
        errno = 0;
        const struct dirent *d = readdir(directory);
        if (!d)
            return word(errno);
        const QByteArray name(d->d_name);
        if (name == "." || name == "..")
            continue;
        if (out->size() >= Most)
            return QStringLiteral("many");
        out->append(name);
    }
}

// Everything in a folder; the folder itself comes after what is in it.
using Visit = std::function<Result(int at, const QByteArray &name, const struct stat &st)>;

Result walk(int at, const QByteArray &name, quint64 device, int depth, Progress *progress, const Visit &visit)
{
    if (progress->cancel)
        return QStringLiteral("cancelled");
    struct stat st;
    if (fstatat(at, name.constData(), &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0)
        return word(errno);
    if (st.st_dev != device)
        return QStringLiteral("mount");
    if (S_ISDIR(st.st_mode)) {
        if (depth >= Deepest)
            return QStringLiteral("deep");
        const Path::Fd folder = openFolder(at, name.constData());
        struct stat same;
        if (!folder.valid())
            return errno == ELOOP || errno == ENOTDIR ? QStringLiteral("changed") : word(errno);
        if (fstat(folder.get(), &same) != 0 || same.st_ino != st.st_ino || same.st_dev != st.st_dev)
            return QStringLiteral("changed");
        QList<QByteArray> list;
        Result result = names(folder.get(), &list);
        if (!result.isEmpty())
            return result;
        for (const QByteArray &entry : std::as_const(list)) {
            result = walk(folder.get(), entry, device, depth + 1, progress, visit);
            if (!result.isEmpty())
                return result;
        }
    }
    return visit(at, name, st);
}

Stamp stampOf(const struct stat &st)
{
    Stamp out;
    out.type = st.st_mode & S_IFMT;
    out.size = st.st_size;
    out.modified = st.st_mtim.tv_sec;
    out.modifiedNanoseconds = st.st_mtim.tv_nsec;
    out.changed = st.st_ctim.tv_sec;
    out.changedNanoseconds = st.st_ctim.tv_nsec;
    out.shared = st.st_nlink > 1;
    return out;
}

// The same file; and, if it was copied, with the same content
bool isSame(const Stamp &stamp, const struct stat &st, bool content)
{
    const Stamp now = stampOf(st);
    if (stamp.type != now.type)
        return false;
    if (!content || S_ISDIR(now.type))
        return true;
    if (stamp.size != now.size || stamp.modified != now.modified || stamp.modifiedNanoseconds != now.modifiedNanoseconds)
        return false;
    return stamp.shared || (stamp.changed == now.changed && stamp.changedNanoseconds == now.changedNanoseconds);
}

Subject lookAt(int at, const QByteArray &name, Progress *progress)
{
    Subject out;
    struct stat st;
    if (fstatat(at, name.constData(), &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0) {
        out.problem = word(errno);
        return out;
    }
    out.device = st.st_dev;
    out.inode = st.st_ino;
    out.folder = S_ISDIR(st.st_mode);
    out.link = S_ISLNK(st.st_mode);
    out.problem = walk(at, name, st.st_dev, 0, progress, [&out](int, const QByteArray &, const struct stat &s) {
        if (out.files + out.folders >= Most)
            return QStringLiteral("many");
        out.stamps.insert(s.st_ino, stampOf(s));
        if (S_ISDIR(s.st_mode)) {
            ++out.folders;
        } else {
            ++out.files;
            if (S_ISREG(s.st_mode))
                out.bytes += s.st_size;
        }
        return QString();
    });
    // Not itself
    if (out.folder && out.problem.isEmpty())
        --out.folders;
    return out;
}

// Deletes what is in the stamps, if it still is that; with content, only if that has not changed either.
Result removeAt(int at, const QByteArray &name, quint64 device, quint64 inode, const Stamps &stamps, bool content, Progress *progress)
{
    struct stat st;
    if (fstatat(at, name.constData(), &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0)
        return word(errno);
    if (st.st_dev != device || st.st_ino != inode)
        return QStringLiteral("changed");
    const auto known = [&stamps, content](const struct stat &s) {
        const auto it = stamps.constFind(s.st_ino);
        return it != stamps.constEnd() && isSame(*it, s, content);
    };
    // All of it is looked at before the first one goes, so that what has changed is not half deleted.
    Progress quiet;
    Result result = walk(at, name, device, 0, &quiet, [&](int, const QByteArray &, const struct stat &s) {
        return progress->cancel ? QStringLiteral("cancelled") : known(s) ? QString() : QStringLiteral("changed");
    });
    if (!result.isEmpty())
        return result;
    return walk(at, name, device, 0, progress, [&](int folder, const QByteArray &entry, const struct stat &) {
        // Again, right before
        struct stat s;
        if (fstatat(folder, entry.constData(), &s, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0)
            return word(errno);
        if (s.st_dev != device || !known(s))
            return QStringLiteral("changed");
        if (unlinkat(folder, entry.constData(), S_ISDIR(s.st_mode) ? AT_REMOVEDIR : 0) == 0) {
            ++progress->done;
            return QString();
        }
        return errno == ENOTEMPTY || errno == EISDIR || errno == ENOTDIR ? QStringLiteral("changed") : word(errno);
    });
}

bool isName(const QByteArray &name)
{
    if (name.isEmpty() || name.size() > NAME_MAX || name == "." || name == "..")
        return false;
    for (const char c : name) {
        if (c == '/' || uchar(c) < 0x20 || c == 0x7f)
            return false;
    }
    return true;
}

// name, name (2), name (3) with the ending kept
QByteArray another(const QByteArray &name, int number)
{
    if (number <= 1)
        return name;
    const QByteArray suffix = " (" + QByteArray::number(number) + ')';
    const qsizetype dot = name.lastIndexOf('.');
    QByteArray stem = dot > 0 ? name.left(dot) : name;
    const QByteArray ending = dot > 0 && name.size() - dot <= 16 ? name.mid(dot) : QByteArray();
    if (ending.isEmpty())
        stem = name;
    qsizetype room = NAME_MAX - suffix.size() - ending.size();
    if (stem.size() > room) {
        while (room > 0 && (uchar(stem[room]) & 0xc0) == 0x80)
            --room;
        stem.truncate(room);
    }
    return stem + suffix + ending;
}

Result copyFile(int from, const QByteArray &name, int to, const QByteArray &newName, const struct stat &st, Progress *progress,
                Stamps *stamps)
{
    const Path::Fd found(openat(from, name.constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC));
    struct stat same;
    if (!found.valid())
        return word(errno);
    if (fstat(found.get(), &same) != 0 || !S_ISREG(same.st_mode) || same.st_ino != st.st_ino || same.st_dev != st.st_dev)
        return QStringLiteral("changed");
    if (Path::isKernel(found.get()))
        return QStringLiteral("special");
    const Path::Fd in(open(("/proc/self/fd/" + QByteArray::number(found.get())).constData(),
                           O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY));
    if (!in.valid())
        return word(errno);
    Path::Fd out(openat(to, newName.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
    if (!out.valid())
        return word(errno);
    auto undo = qScopeGuard([to, &newName] { unlinkat(to, newName.constData(), 0); });
    QByteArray buffer(256 * 1024, Qt::Uninitialized);
    for (;;) {
        if (progress->cancel)
            return QStringLiteral("cancelled");
        const ssize_t n = read(in.get(), buffer.data(), size_t(buffer.size()));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return word(errno);
        if (n == 0)
            break;
        for (ssize_t done = 0; done < n;) {
            const ssize_t w = write(out.get(), buffer.constData() + done, size_t(n - done));
            if (w < 0 && errno == EINTR)
                continue;
            if (w <= 0)
                return word(w < 0 ? errno : EIO);
            done += w;
        }
    }
    const struct timespec times[2] = {same.st_atim, same.st_mtim};
    // Not every file system has rights and times; the content is what counts.
    if (fchmod(out.get(), same.st_mode & 0777) != 0 || futimens(out.get(), times) != 0)
        errno = 0;
    if (fsync(out.get()) != 0)
        return word(errno);
    const int fd = out.release();
    if (close(fd) != 0)
        return word(errno);
    // Whether it was written to while it was copied; last, for the disk may take its time.
    struct stat after;
    if (fstat(in.get(), &after) != 0 || !isSame(stampOf(same), after, true))
        return QStringLiteral("changed");
    stamps->insert(same.st_ino, stampOf(same));
    undo.dismiss();
    return QString();
}

Result copyTree(int from, const QByteArray &name, int to, const QByteArray &newName, quint64 device, int depth, int *left, Progress *progress,
                Stamps *stamps)
{
    if (progress->cancel)
        return QStringLiteral("cancelled");
    if (--*left < 0)
        return QStringLiteral("changed");
    struct stat st;
    if (fstatat(from, name.constData(), &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0)
        return word(errno);
    if (st.st_dev != device)
        return QStringLiteral("mount");
    Result result;
    if (S_ISREG(st.st_mode)) {
        result = copyFile(from, name, to, newName, st, progress, stamps);
    } else if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        const ssize_t n = readlinkat(from, name.constData(), target, sizeof target - 1);
        if (n <= 0)
            return word(errno);
        target[n] = 0;
        if (symlinkat(target, to, newName.constData()) != 0)
            result = word(errno);
        else
            stamps->insert(st.st_ino, stampOf(st));
    } else if (S_ISDIR(st.st_mode)) {
        if (depth >= Deepest)
            return QStringLiteral("deep");
        const Path::Fd source = openFolder(from, name.constData());
        if (!source.valid())
            return word(errno);
        struct stat same;
        if (fstat(source.get(), &same) != 0 || same.st_ino != st.st_ino || same.st_dev != st.st_dev)
            return QStringLiteral("changed");
        QList<QByteArray> list;
        result = names(source.get(), &list);
        if (!result.isEmpty())
            return result;
        if (mkdirat(to, newName.constData(), 0700) != 0)
            return word(errno);
        const Path::Fd target = openFolder(to, newName.constData());
        if (!target.valid()) {
            result = word(errno);
            unlinkat(to, newName.constData(), AT_REMOVEDIR);
            return result;
        }
        QList<QByteArray> made;
        for (const QByteArray &entry : std::as_const(list)) {
            result = copyTree(source.get(), entry, target.get(), entry, device, depth + 1, left, progress, stamps);
            if (!result.isEmpty())
                break;
            made.append(entry);
        }
        if (!result.isEmpty()) {
            // Only what came from here is taken away again, and not if it is something else by now.
            for (const QByteArray &entry : std::as_const(made)) {
                Progress quiet;
                const Subject subject = lookAt(target.get(), entry, &quiet);
                if (subject.problem.isEmpty())
                    removeAt(target.get(), entry, subject.device, subject.inode, subject.stamps, false, &quiet);
            }
            unlinkat(to, newName.constData(), AT_REMOVEDIR);
            return result;
        }
        stamps->insert(st.st_ino, stampOf(st));
        // The owner stays able to delete it.
        if (fchmod(target.get(), (st.st_mode & 0777) | 0700) != 0)
            errno = 0;
    } else {
        return QStringLiteral("special");
    }
    if (result.isEmpty())
        ++progress->done;
    return result;
}

// Never over something else
Result renameNew(int from, const QByteArray &name, int to, const QByteArray &newName, int *error)
{
    *error = 0;
    if (syscall(SYS_renameat2, from, name.constData(), to, newName.constData(), RENAME_NOREPLACE) == 0)
        return QString();
    *error = errno;
    return *error == EINVAL || *error == ENOSYS ? QStringLiteral("other") : word(*error);
}

// Renames to the first name that is free.
Result renameFree(int from, const QByteArray &name, int to, const QByteArray &wanted, QByteArray *made, int *error)
{
    for (int number = 1; number < 1000; ++number) {
        *made = another(wanted, number);
        const Result result = renameNew(from, name, to, *made, error);
        if (*error != EEXIST)
            return result;
    }
    return QStringLiteral("exists");
}

// Under a name that tells it is unfinished until it is whole. 'made' is the name then.
Result copyInto(int from, const QByteArray &name, const Subject &subject, int to, Progress *progress, QByteArray *made, Stamps *stamps)
{
    struct statvfs fs;
    if (fstatvfs(to, &fs) == 0 && subject.bytes > qint64(fs.f_bavail) * qint64(fs.f_frsize))
        return QStringLiteral("full");
    const QByteArray unfinished = ".asteroid-files-" + QByteArray::number(QRandomGenerator::global()->generate64(), 16) + ".part";
    int left = subject.files + subject.folders + 1;
    Result result = copyTree(from, name, to, unfinished, subject.device, 0, &left, progress, stamps);
    if (!result.isEmpty())
        return result;
    int error;
    result = renameFree(to, unfinished, to, name, made, &error);
    if (!result.isEmpty()) {
        Progress quiet;
        const Subject copy = lookAt(to, unfinished, &quiet);
        if (copy.problem.isEmpty())
            removeAt(to, unfinished, copy.device, copy.inode, copy.stamps, false, &quiet);
    }
    return result;
}

// A folder into itself?
bool inside(int from, const QByteArray &name, int to)
{
    struct stat st;
    if (fstatat(from, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISDIR(st.st_mode))
        return false;
    return below(where(to), Path::join(where(from), name));
}

}

bool isPlace(const QByteArray &folder)
{
    const auto list = roots();
    for (const QByteArray &root : list) {
        if (below(folder, root))
            return true;
    }
    return false;
}

bool mayChange(const QByteArray &path)
{
    Result problem;
    const Path::Fd parent = openParent(path, &problem);
    if (!parent.valid() || faccessat(parent.get(), ".", W_OK | X_OK, 0) != 0)
        return false;
    // Somebody else's in a folder for all
    struct stat folder, st;
    if (fstat(parent.get(), &folder) != 0
        || fstatat(parent.get(), Path::name(path).constData(), &st, AT_SYMLINK_NOFOLLOW) != 0)
        return false;
    return !(folder.st_mode & S_ISVTX) || geteuid() == 0 || st.st_uid == geteuid() || folder.st_uid == geteuid();
}

bool mayAdd(const QByteArray &folder)
{
    Result problem;
    const Path::Fd fd = openPlace(folder, &problem);
    return fd.valid() && faccessat(fd.get(), ".", W_OK | X_OK, 0) == 0;
}

Subject look(const QByteArray &path, Progress *progress)
{
    Subject out;
    const Path::Fd parent = openParent(path, &out.problem);
    return parent.valid() ? lookAt(parent.get(), Path::name(path), progress) : out;
}

Result remove(const QByteArray &path, const Subject &asked, Progress *progress)
{
    Result problem;
    const Path::Fd parent = openParent(path, &problem);
    return parent.valid() ? removeAt(parent.get(), Path::name(path), asked.device, asked.inode, asked.stamps, false, progress)
                          : problem;
}

Result rename(const QByteArray &path, const QByteArray &name)
{
    if (!isName(name))
        return QStringLiteral("name");
    Result problem;
    const Path::Fd parent = openParent(path, &problem);
    int error;
    return parent.valid() ? renameNew(parent.get(), Path::name(path), parent.get(), name, &error) : problem;
}

Result makeFolder(const QByteArray &folder, const QByteArray &name)
{
    if (!isName(name))
        return QStringLiteral("name");
    Result problem;
    const Path::Fd fd = openPlace(folder, &problem);
    if (!fd.valid())
        return problem;
    return mkdirat(fd.get(), name.constData(), 0755) == 0 ? QString() : word(errno);
}

Result copy(const QByteArray &path, const QByteArray &folder, Progress *progress, QByteArray *made)
{
    // A copy may come from anywhere.
    const Path::Fd from(open(Path::parent(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK));
    if (!from.valid())
        return word(errno);
    if (Path::isKernel(from.get()))
        return QStringLiteral("place");
    Result problem;
    const Path::Fd to = openPlace(folder, &problem);
    if (!to.valid())
        return problem;
    const QByteArray name = Path::name(path);
    if (name.isEmpty() || name == "/" || name == "." || name == "..")
        return QStringLiteral("place");
    if (inside(from.get(), name, to.get()))
        return QStringLiteral("inside");
    const Path::Fd source(openat(from.get(), name.constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC));
    if (!source.valid())
        return word(errno);
    if (Path::isKernel(source.get()))
        return QStringLiteral("place");
    const Subject subject = lookAt(from.get(), name, progress);
    if (!subject.problem.isEmpty())
        return subject.problem;
    QByteArray newName;
    Stamps stamps;
    const Result result = copyInto(from.get(), name, subject, to.get(), progress, &newName, &stamps);
    *made = Path::join(where(to.get()), newName);
    return result;
}

Result move(const QByteArray &path, const QByteArray &folder, Progress *progress, QByteArray *made)
{
    Result problem;
    const Path::Fd from = openParent(path, &problem);
    if (!from.valid())
        return problem;
    const Path::Fd to = openPlace(folder, &problem);
    if (!to.valid())
        return problem;
    const QByteArray name = Path::name(path);
    const QByteArray target = where(to.get());
    if (where(from.get()) == target) {
        *made = Path::join(target, name);
        return QString();
    }
    if (inside(from.get(), name, to.get()))
        return QStringLiteral("inside");
    QByteArray newName;
    int error;
    Result result = renameFree(from.get(), name, to.get(), name, &newName, &error);
    *made = Path::join(target, newName);
    if (error != EXDEV)
        return result;
    // To another file system: what was copied, and only that, is deleted.
    const Subject subject = lookAt(from.get(), name, progress);
    if (!subject.problem.isEmpty())
        return subject.problem;
    Stamps stamps;
    result = copyInto(from.get(), name, subject, to.get(), progress, &newName, &stamps);
    if (!result.isEmpty())
        return result;
    *made = Path::join(target, newName);
    if (fsync(to.get()) != 0)
        return QStringLiteral("other");
    return removeAt(from.get(), name, subject.device, subject.inode, stamps, true, progress);
}

}
