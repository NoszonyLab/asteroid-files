// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// What the control file of an ipk says. Nothing of the package is unpacked.
namespace Package {

struct Field
{
    QString name;
    QString value;
};

struct Control
{
    // "", "broken" or "compression" (a compression that is not read)
    QString problem;
    QList<Field> fields;
};

Control read(int fd, qint64 size);
QList<Field> parse(const QByteArray &control);

}
