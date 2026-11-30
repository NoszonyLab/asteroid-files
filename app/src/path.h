// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

#include <sys/stat.h>

// Names are bytes. QML gets them as a handle (percent-encoded, nothing is lost) and as a text to show.
namespace Path {

QString handle(const QByteArray &path);
QByteArray raw(const QString &handle);

// One line without control and direction characters; a byte that is no UTF-8 as \xNN
QString shown(const QByteArray &name);
// Of a text in a file: joiners stay
QString shownText(const QString &text);

QByteArray name(const QByteArray &path);
QByteArray parent(const QByteArray &path);
QByteArray join(const QByteArray &directory, const QByteArray &name);

enum class Problem { None, Gone, Denied, Loop, Special, Kernel, NotDirectory, Busy, Other };
Problem problem(int error);
// A word for QML
QString word(Problem problem);

// A kernel interface such as /proc, where reading may do something
bool isKernel(int fd);

class Fd
{
public:
    explicit Fd(int fd = -1) : m_fd(fd) {}
    Fd(Fd &&other) : m_fd(other.release()) {}
    Fd &operator=(Fd &&other);
    ~Fd() { reset(); }
    int get() const { return m_fd; }
    bool valid() const { return m_fd >= 0; }
    int release();
    void reset();

private:
    Q_DISABLE_COPY(Fd)
    int m_fd;
};

// Opens a regular file to read. What is something else is never opened, not even for a moment.
Fd openRegular(const QByteArray &path, struct stat *st, Problem *problem);

}
