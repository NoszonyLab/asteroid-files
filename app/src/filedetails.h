// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "path.h"

#include <QObject>
#include <QStringList>
#include <QVariantList>

// What a file is, by what is in it
class FileDetails : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString handle READ handle WRITE setHandle NOTIFY handleChanged)
    Q_PROPERTY(QString name READ name NOTIFY handleChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY handleChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    // text, picture, media, package, folder, pipe, socket, device, kernel, empty, data or a problem
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    // What it is called, such as "PNG", or nothing
    Q_PROPERTY(QString format READ format NOTIFY changed)
    Q_PROPERTY(QString size READ size NOTIFY changed)
    Q_PROPERTY(QString date READ date NOTIFY changed)
    Q_PROPERTY(QString rights READ rights NOTIFY changed)
    Q_PROPERTY(QString owner READ owner NOTIFY changed)
    Q_PROPERTY(QString target READ target NOTIFY changed)
    Q_PROPERTY(QStringList hex READ hex NOTIFY changed)
    // Of a package: name and value
    Q_PROPERTY(QVariantList fields READ fields NOTIFY changed)
    Q_PROPERTY(QString packageProblem READ packageProblem NOTIFY changed)

public:
    struct Found
    {
        QString kind;
        QString format;
        struct stat st = {};
        bool known = false;
        QByteArray target;
        QString owner;
        QStringList hex;
        QVariantList fields;
        QString packageProblem;
    };

    explicit FileDetails(QObject *parent = nullptr);

    QString handle() const { return Path::handle(m_path); }
    void setHandle(const QString &handle);
    QString name() const { return Path::shown(Path::name(m_path)); }
    QString folder() const { return Path::shown(Path::parent(m_path)); }
    bool ready() const { return !m_found.kind.isEmpty(); }
    QString kind() const { return m_found.kind; }
    QString format() const { return m_found.format; }
    QString size() const;
    QString date() const;
    QString rights() const;
    QString owner() const { return m_found.owner; }
    QString target() const { return Path::shown(m_found.target); }
    QStringList hex() const { return m_found.hex; }
    QVariantList fields() const { return m_found.fields; }
    QString packageProblem() const { return m_found.packageProblem; }

    Q_INVOKABLE void refresh();

    static Found look(const QByteArray &path);
    // The kind and the format by the first bytes
    static QString recognize(const QByteArray &head, const QByteArray &name, QString *format);

signals:
    void handleChanged();
    void changed();

private:
    QByteArray m_path;
    Found m_found;
    quint64 m_generation = 0;
};
