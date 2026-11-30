// SPDX-License-Identifier: GPL-3.0-or-later
#include "directory.h"
#include "jobs.h"

#include <QDateTime>
#include <QLocale>

Directory::Directory(QObject *parent)
    : QAbstractListModel(parent)
    , m_progress(std::make_shared<std::atomic<int>>(0))
{
    m_poll.setInterval(3000);
    connect(&m_poll, &QTimer::timeout, this, [this] { start(true); });
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &Directory::progressChanged);
}

Directory::~Directory()
{
    if (m_cancel)
        *m_cancel = true;
}

void Directory::setPath(const QString &handle)
{
    const QByteArray path = Path::raw(handle);
    if (path == m_path)
        return;
    m_path = path;
    emit pathChanged();
    start(false);
}

QString Directory::state() const
{
    if (m_busy)
        return QStringLiteral("busy");
    if (!m_listing)
        return QStringLiteral("reading");
    if (m_listing->problem != Path::Problem::None)
        return Path::word(m_listing->problem);
    return QStringLiteral("ready");
}

int Directory::hiddenCount() const
{
    return m_listing && !m_showHidden ? int(m_listing->entries.size() - m_rows.size()) : 0;
}

QString Directory::order() const
{
    return m_order == Order::Name ? QStringLiteral("name") : m_order == Order::Newest ? QStringLiteral("newest")
                                                                                     : QStringLiteral("largest");
}

void Directory::setOrder(const QString &word)
{
    const Order order = word == QLatin1String("newest") ? Order::Newest
        : word == QLatin1String("largest")              ? Order::Largest
                                                        : Order::Name;
    if (order == m_order)
        return;
    m_order = order;
    emit orderChanged();
    rearrange();
}

void Directory::setShowHidden(bool show)
{
    if (show == m_showHidden)
        return;
    m_showHidden = show;
    emit showHiddenChanged();
    rearrange();
}

void Directory::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    emit activeChanged();
    if (active) {
        m_poll.start();
        // In full: a file that grows does not change its folder.
        if (m_listing)
            start(false);
    } else {
        m_poll.stop();
    }
}

void Directory::refresh()
{
    start(false);
}

// Reads again. An unfinished look for changes is enough of one; an unfinished reading is not needed any more.
void Directory::start(bool onlyIfStale)
{
    if (m_path.isEmpty() || (onlyIfStale && m_reading))
        return;
    if (m_cancel)
        *m_cancel = true;
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    m_progress = std::make_shared<std::atomic<int>>(0);
    const quint64 generation = ++m_generation;
    struct Result
    {
        std::shared_ptr<const Listing> listing;
        std::vector<int> rows;
    };
    const auto job = [this, generation, path = m_path, old = onlyIfStale ? m_listing : nullptr, cancel = m_cancel,
                      progress = m_progress, order = m_order, hidden = m_showHidden]() -> Jobs::Done {
        auto result = std::make_shared<Result>();
        if (!old || isStale(*old)) {
            auto listing = std::make_shared<Listing>(list(path, progress.get(), cancel.get()));
            result->rows = arrange(listing->entries, order, hidden, cancel.get());
            result->listing = listing;
        }
        return [this, generation, result, order, hidden] {
            if (generation != m_generation)
                return;
            m_reading = false;
            m_tick.stop();
            if (!result->listing)
                return;
            const bool same = m_listing && m_listing->problem == result->listing->problem
                && m_listing->entries == result->listing->entries && m_rows == result->rows;
            if (!same)
                beginResetModel();
            const QByteArray path = result->listing->path;
            m_listing = result->listing;
            if (!same) {
                m_rows = std::move(result->rows);
                endResetModel();
            }
            m_busy = false;
            if (path != m_path) {
                m_path = path;
                emit pathChanged();
            }
            emit changed();
            if (order != m_order || hidden != m_showHidden)
                rearrange();
        };
    };
    m_reading = true;
    m_busy = !Jobs::run(this, job);
    if (m_busy)
        m_reading = false;
    else if (!onlyIfStale)
        m_tick.start();
    emit changed();
}

void Directory::rearrange()
{
    if (!m_listing)
        return; // the reading does it
    if (m_reading) {
        // Its result has the new order.
        start(false);
        return;
    }
    const quint64 generation = ++m_generation;
    m_reading = true;
    const bool running = Jobs::run(this, [this, generation, listing = m_listing, order = m_order, hidden = m_showHidden]() -> Jobs::Done {
        auto rows = std::make_shared<std::vector<int>>(arrange(listing->entries, order, hidden));
        return [this, generation, rows] {
            if (generation != m_generation)
                return;
            m_reading = false;
            beginResetModel();
            m_rows = std::move(*rows);
            endResetModel();
            emit changed();
        };
    });
    if (!running)
        m_reading = false;
}

int Directory::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant Directory::data(const QModelIndex &index, int role) const
{
    if (!m_listing || index.row() < 0 || index.row() >= int(m_rows.size()))
        return QVariant();
    const Entry &entry = m_listing->entries[m_rows[index.row()]];
    switch (role) {
    case NameRole:
        return Path::shown(entry.name);
    case HandleRole:
        return Path::handle(Path::join(m_path, entry.name));
    case SymbolRole:
        return symbol(entry);
    case DetailRole:
        if (entry.type == Entry::File)
            return QString(size(entry.size) + QStringLiteral("  ") + date(entry.modified));
        return entry.modified ? date(entry.modified) : QString();
    case FolderRole:
        return entry.type == Entry::Folder;
    case LinkRole:
        return entry.link;
    case HiddenRole:
        return entry.hidden();
    }
    return QVariant();
}

QHash<int, QByteArray> Directory::roleNames() const
{
    return {{NameRole, "name"}, {HandleRole, "handle"}, {SymbolRole, "symbol"}, {DetailRole, "detail"},
            {FolderRole, "folder"}, {LinkRole, "link"}, {HiddenRole, "hidden"}};
}

int Directory::rowOf(const QString &handle) const
{
    const QByteArray path = Path::raw(handle);
    if (!m_listing || Path::parent(path) != m_path)
        return -1;
    const QByteArray name = Path::name(path);
    for (int i = 0; i < int(m_rows.size()); ++i) {
        if (m_listing->entries[m_rows[i]].name == name)
            return i;
    }
    return -1;
}

QString Directory::handleAt(int row) const
{
    if (!m_listing || row < 0 || row >= int(m_rows.size()))
        return QString();
    return Path::handle(Path::join(m_path, m_listing->entries[m_rows[row]].name));
}

QString Directory::size(qint64 bytes)
{
    const QLocale locale;
    if (bytes < 1024)
        return locale.toString(bytes) + QStringLiteral(" B");
    static const char *units[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    double value = double(bytes) / 1024;
    int i = 0;
    while (value >= 999.5 && i < 5) {
        value /= 1024;
        ++i;
    }
    return locale.toString(value, 'f', value < 9.95 ? 1 : 0) + QLatin1Char(' ') + QLatin1String(units[i]);
}

QString Directory::date(qint64 seconds)
{
    const QDateTime time = QDateTime::fromSecsSinceEpoch(seconds);
    const QDateTime now = QDateTime::currentDateTime();
    const QLocale locale;
    if (time.date() == now.date())
        return locale.toString(time.time(), QStringLiteral("HH:mm"));
    if (time.date().year() == now.date().year())
        return locale.toString(time.date(), QStringLiteral("d MMM"));
    return locale.toString(time.date(), QStringLiteral("d MMM yyyy"));
}
