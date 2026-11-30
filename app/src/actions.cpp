// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions.h"
#include "directory.h"
#include "jobs.h"

Actions::Actions(QObject *parent)
    : QObject(parent)
{
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &Actions::doneChanged);
}

Actions::~Actions()
{
    cancel();
    if (m_counting)
        m_counting->cancel = true;
}

void Actions::hold(const QString &handle, bool moves)
{
    m_held = Path::raw(handle);
    m_heldMoves = moves;
    emit heldChanged();
}

void Actions::drop()
{
    hold(QString(), false);
}

QString Actions::editable(const QString &handle) const
{
    const QByteArray name = Path::name(Path::raw(handle));
    const QString text = QString::fromUtf8(name);
    return text.toUtf8() == name && Path::shown(name) == text ? text : QString();
}

void Actions::check(const QString &handle)
{
    if (!Jobs::run(this, [this, handle]() -> Jobs::Done {
            const bool can = Changes::mayChange(Path::raw(handle));
            return [this, handle, can] { emit checked(handle, can); };
        }))
        emit checked(handle, false);
}

void Actions::checkFolder(const QString &handle)
{
    if (!Jobs::run(this, [this, handle]() -> Jobs::Done {
            const bool can = Changes::mayAdd(Path::raw(handle));
            return [this, handle, can] { emit checked(handle, can); };
        }))
        emit checked(handle, false);
}

void Actions::count(const QString &handle)
{
    if (m_counting)
        m_counting->cancel = true;
    m_counting = std::make_shared<Changes::Progress>();
    m_countedPath.clear();
    const quint64 generation = ++m_countGeneration;
    const QByteArray path = Path::raw(handle);
    if (!Jobs::run(this, [this, handle, path, generation, progress = m_counting]() -> Jobs::Done {
            const Changes::Subject subject = Changes::look(path, progress.get());
            return [this, handle, path, generation, subject] {
                if (generation != m_countGeneration)
                    return;
                m_countedPath = path;
                m_counted = subject;
                emit counted(handle, subject.problem, subject.folder, subject.link, subject.files, subject.folders,
                             Directory::size(subject.bytes));
            };
        }))
        emit counted(handle, QStringLiteral("busy"), false, false, 0, 0, QString());
}

bool Actions::run(std::function<Changes::Result(Changes::Progress *, QByteArray *)> change, std::function<void(const QString &)> after)
{
    if (m_busy)
        return false;
    m_progress = std::make_shared<Changes::Progress>();
    m_busy = Jobs::run(this, [this, change = std::move(change), after = std::move(after), progress = m_progress]() -> Jobs::Done {
        QByteArray made;
        const Changes::Result result = change(progress.get(), &made);
        return [this, result, made, after] {
            m_busy = false;
            m_tick.stop();
            if (after)
                after(result);
            emit changed();
            emit finished(result, made.isEmpty() ? QString() : Path::handle(made));
        };
    });
    if (m_busy)
        m_tick.start();
    emit changed();
    emit doneChanged();
    return m_busy;
}

bool Actions::remove(const QString &handle)
{
    const QByteArray path = Path::raw(handle);
    if (path.isEmpty() || path != m_countedPath || !m_counted.problem.isEmpty())
        return false;
    m_countedPath.clear(); // asked again before it is done again
    return run([path, asked = m_counted](Changes::Progress *progress, QByteArray *) {
        return Changes::remove(path, asked, progress);
    }, [this, path](const QString &) {
        if (m_held == path)
            drop();
    });
}

bool Actions::rename(const QString &handle, const QString &name)
{
    const QByteArray path = Path::raw(handle);
    const QByteArray bytes = name.trimmed().toUtf8();
    return run([path, bytes](Changes::Progress *, QByteArray *made) {
        *made = Path::join(Path::parent(path), bytes);
        return Changes::rename(path, bytes);
    }, [this, path](const QString &) {
        if (m_held == path)
            drop();
    });
}

bool Actions::makeFolder(const QString &handle, const QString &name)
{
    const QByteArray folder = Path::raw(handle);
    const QByteArray bytes = name.trimmed().toUtf8();
    return run([folder, bytes](Changes::Progress *, QByteArray *made) {
        *made = Path::join(folder, bytes);
        return Changes::makeFolder(folder, bytes);
    });
}

bool Actions::put(const QString &handle)
{
    if (m_held.isEmpty())
        return false;
    const QByteArray folder = Path::raw(handle);
    return run([folder, path = m_held, moves = m_heldMoves](Changes::Progress *progress, QByteArray *made) {
        return moves ? Changes::move(path, folder, progress, made) : Changes::copy(path, folder, progress, made);
    }, [this](const QString &problem) {
        if (problem.isEmpty())
            drop();
    });
}

void Actions::cancel()
{
    if (m_progress)
        m_progress->cancel = true;
}
