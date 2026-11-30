// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "listing.h"

#include <QAbstractListModel>
#include <QTimer>

#include <memory>

class Directory : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString title READ title NOTIFY pathChanged)
    Q_PROPERTY(QString shownPath READ shownPath NOTIFY pathChanged)
    // reading, ready or a problem
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY changed)
    Q_PROPERTY(bool more READ more NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString order READ order WRITE setOrder NOTIFY orderChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    // Looks for changes now and then while it is
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    enum Role { NameRole = Qt::UserRole + 1, HandleRole, SymbolRole, DetailRole, FolderRole, LinkRole, HiddenRole };

    explicit Directory(QObject *parent = nullptr);
    ~Directory() override;

    QString path() const { return Path::handle(m_path); }
    void setPath(const QString &handle);
    QString title() const { return Path::shown(Path::name(m_path)); }
    QString shownPath() const { return Path::shown(m_path); }
    QString state() const;
    int count() const { return int(m_rows.size()); }
    int hiddenCount() const;
    bool more() const { return m_listing && m_listing->more; }
    int progress() const { return *m_progress; }
    QString order() const;
    void setOrder(const QString &order);
    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);
    bool active() const { return m_active; }
    void setActive(bool active);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void refresh();
    // The row with this name, or -1
    Q_INVOKABLE int rowOf(const QString &handle) const;
    Q_INVOKABLE QString handleAt(int row) const;

    static QString size(qint64 bytes);
    static QString date(qint64 seconds);

signals:
    void pathChanged();
    void changed();
    void progressChanged();
    void orderChanged();
    void showHiddenChanged();
    void activeChanged();

private:
    void start(bool onlyIfStale);
    void rearrange();

    QByteArray m_path;
    std::shared_ptr<const Listing> m_listing;
    std::vector<int> m_rows;
    Order m_order = Order::Name;
    bool m_showHidden = false;
    bool m_active = false;
    bool m_reading = false;
    bool m_busy = false; // too many threads
    quint64 m_generation = 0;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::shared_ptr<std::atomic<int>> m_progress;
    QTimer m_poll;
    QTimer m_tick;
};
