// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "path.h"

#include <atomic>
#include <vector>

struct Entry
{
    enum Type : quint8 { File, Folder, Link, Pipe, Socket, Device, Unknown };

    QByteArray name;
    qint64 size = 0;
    qint64 modified = 0;
    Type type = Unknown; // of what a link leads to; Link if that is not there
    bool link = false;

    bool hidden() const { return name.startsWith('.'); }
    bool operator==(const Entry &o) const
    {
        return name == o.name && size == o.size && modified == o.modified && type == o.type && link == o.link;
    }
};

struct Listing
{
    static constexpr int Most = 100000;

    std::vector<Entry> entries;
    Path::Problem problem = Path::Problem::None;
    QByteArray path; // without links
    bool more = false; // than Most
    // To see cheaply whether the directory changed
    quint64 device = 0, inode = 0;
    qint64 changedSeconds = 0, changedNanoseconds = 0;
};

enum class Order { Name, Newest, Largest };

Listing list(const QByteArray &path, std::atomic<int> *progress, const std::atomic<bool> *cancel, int most = Listing::Most);

// The rows to show: folders first
std::vector<int> arrange(const std::vector<Entry> &entries, Order order, bool hidden, const std::atomic<bool> *cancel = nullptr);

// Whether the directory may differ from the listing
bool isStale(const Listing &listing);

// What the name says, for the symbol in a list: folder, text, picture, sound, film, package, archive, link, special, file
QString symbol(const Entry &entry);
