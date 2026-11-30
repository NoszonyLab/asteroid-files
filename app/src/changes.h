// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "path.h"

#include <QHash>

#include <atomic>

// What is done to files. Links are never followed, nothing is ever overwritten.
namespace Changes {

constexpr int Deepest = 60;
constexpr int Most = 200000;

// "" is good. Else: gone, denied, exists, name, full, changed (not what was asked about), mount, deep, many,
// inside (a folder into itself), place (not here), cancelled, other
using Result = QString;

// By which a file is known again
struct Stamp
{
    mode_t type = 0;
    qint64 size = 0;
    qint64 modified = 0, modifiedNanoseconds = 0;
    qint64 changed = 0, changedNanoseconds = 0;
    bool shared = false; // has more names, the loss of which changes it, too
};
// By the inode
using Stamps = QHash<quint64, Stamp>;

// What was asked about
struct Subject
{
    Result problem;
    bool folder = false;
    bool link = false;
    quint64 device = 0;
    quint64 inode = 0;
    int files = 0; // in a folder, all the way down, what is no folder
    int folders = 0;
    qint64 bytes = 0;
    Stamps stamps;
};

struct Progress
{
    std::atomic<bool> cancel{false};
    std::atomic<int> done{0};
};

// Where files may be changed at all: below the home, /tmp, /cache and where cards are mounted
bool isPlace(const QByteArray &folder);
// Whether what is there may be deleted, moved or renamed
bool mayChange(const QByteArray &path);
// Whether something may be put into the folder
bool mayAdd(const QByteArray &folder);

Subject look(const QByteArray &path, Progress *progress);
// Deletes just that: stops at what was not there when it was counted.
Result remove(const QByteArray &path, const Subject &asked, Progress *progress);
Result rename(const QByteArray &path, const QByteArray &name);
Result makeFolder(const QByteArray &folder, const QByteArray &name);
// Copies or moves into the folder, under another name if there is one like it
Result copy(const QByteArray &path, const QByteArray &folder, Progress *progress, QByteArray *made);
Result move(const QByteArray &path, const QByteArray &folder, Progress *progress, QByteArray *made);

}
