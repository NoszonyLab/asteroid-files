// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "changes.h"

#include <QObject>
#include <QTimer>

#include <memory>

// The changes as QML has them done, one at a time
class Actions : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(int done READ done NOTIFY doneChanged)
    // What waits to be put somewhere
    Q_PROPERTY(QString held READ held NOTIFY heldChanged)
    Q_PROPERTY(QString heldName READ heldName NOTIFY heldChanged)
    Q_PROPERTY(bool heldMoves READ heldMoves NOTIFY heldChanged)

public:
    explicit Actions(QObject *parent = nullptr);
    ~Actions() override;

    bool busy() const { return m_busy; }
    int done() const { return m_progress ? m_progress->done.load() : 0; }
    QString held() const { return m_held.isEmpty() ? QString() : Path::handle(m_held); }
    QString heldName() const { return Path::shown(Path::name(m_held)); }
    bool heldMoves() const { return m_heldMoves; }

    Q_INVOKABLE void hold(const QString &handle, bool moves);
    Q_INVOKABLE void drop();
    // The name as it can be typed, or nothing if it cannot
    Q_INVOKABLE QString editable(const QString &handle) const;

    // Answered by checked()
    Q_INVOKABLE void check(const QString &handle);
    Q_INVOKABLE void checkFolder(const QString &handle);
    // Answered by counted()
    Q_INVOKABLE void count(const QString &handle);

    // Answered by finished(). What is removed is what was counted.
    Q_INVOKABLE bool remove(const QString &handle);
    Q_INVOKABLE bool rename(const QString &handle, const QString &name);
    Q_INVOKABLE bool makeFolder(const QString &handle, const QString &name);
    Q_INVOKABLE bool put(const QString &handle);
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void doneChanged();
    void heldChanged();
    void checked(const QString &handle, bool can);
    void counted(const QString &handle, const QString &problem, bool folder, bool link, int files, int folders,
                 const QString &size);
    void finished(const QString &problem, const QString &handle);

private:
    bool run(std::function<Changes::Result(Changes::Progress *, QByteArray *)> change, std::function<void(const QString &)> after = {});

    bool m_busy = false;
    QByteArray m_held;
    bool m_heldMoves = false;
    QByteArray m_countedPath;
    Changes::Subject m_counted;
    quint64 m_countGeneration = 0;
    std::shared_ptr<Changes::Progress> m_progress;
    std::shared_ptr<Changes::Progress> m_counting;
    QTimer m_tick;
};
