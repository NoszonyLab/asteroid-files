// SPDX-License-Identifier: GPL-3.0-or-later
#include "places.h"
#include "directory.h"
#include "jobs.h"

#include <QFile>
#include <QStandardPaths>

#include <memory>
#include <sys/statvfs.h>
#include <unistd.h>

Places::Places(QObject *parent)
    : QAbstractListModel(parent)
{
    refresh();
}

QByteArray Places::home()
{
    const QByteArray home = qgetenv("HOME");
    return home.startsWith('/') ? home : QByteArray("/");
}

void Places::refresh()
{
    const auto standard = [](QStandardPaths::StandardLocation location) {
        return QFile::encodeName(QStandardPaths::writableLocation(location));
    };
    const QList<Place> wanted = {
        {QStringLiteral("home"), home(), -1},
        {QStringLiteral("downloads"), standard(QStandardPaths::DownloadLocation), -1},
        {QStringLiteral("pictures"), standard(QStandardPaths::PicturesLocation), -1},
        {QStringLiteral("cache"), "/cache", -1},
        {QStringLiteral("launcher"), "/usr/share/asteroid-launcher", -1},
        {QStringLiteral("temporary"), "/tmp", -1},
        {QStringLiteral("root"), "/", -1},
    };
    Jobs::run(this, [this, wanted]() -> Jobs::Done {
        auto found = std::make_shared<QList<Place>>();
        for (Place place : wanted) {
            struct stat st;
            if (place.path.isEmpty() || stat(place.path.constData(), &st) != 0 || !S_ISDIR(st.st_mode)
                || access(place.path.constData(), R_OK | X_OK) != 0)
                continue;
            struct statvfs fs;
            if ((place.word == QLatin1String("home") || place.word == QLatin1String("cache"))
                && statvfs(place.path.constData(), &fs) == 0)
                place.free = qint64(fs.f_bavail) * qint64(fs.f_frsize);
            found->append(place);
        }
        return [this, found] {
            beginResetModel();
            m_places = *found;
            m_ready = true;
            endResetModel();
            emit changed();
        };
    });
}

int Places::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_places.size());
}

QVariant Places::data(const QModelIndex &index, int role) const
{
    if (index.row() < 0 || index.row() >= m_places.size())
        return QVariant();
    const Place &place = m_places[index.row()];
    switch (role) {
    case Qt::UserRole + 1:
        return place.word;
    case Qt::UserRole + 2:
        return Path::handle(place.path);
    case Qt::UserRole + 3:
        return Path::shown(place.path);
    case Qt::UserRole + 4:
        return place.free < 0 ? QString() : Directory::size(place.free);
    }
    return QVariant();
}

QHash<int, QByteArray> Places::roleNames() const
{
    return {{Qt::UserRole + 1, "word"}, {Qt::UserRole + 2, "handle"}, {Qt::UserRole + 3, "shownPath"},
            {Qt::UserRole + 4, "free"}};
}
