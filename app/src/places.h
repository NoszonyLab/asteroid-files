// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QList>

// Where one starts: the places that are there and can be read
class Places : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)

public:
    struct Place
    {
        QString word; // home, downloads, pictures, cache, launcher, temporary or root
        QByteArray path;
        qint64 free = -1;
    };

    explicit Places(QObject *parent = nullptr);

    bool ready() const { return m_ready; }
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void refresh();

    static QByteArray home();

signals:
    void changed();

private:
    QList<Place> m_places;
    bool m_ready = false;
};
