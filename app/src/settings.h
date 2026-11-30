// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QSettings>

// How folders are shown
class Settings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString order READ order WRITE setOrder NOTIFY changed)
    Q_PROPERTY(bool hidden READ hidden WRITE setHidden NOTIFY changed)

public:
    QString order() const { return m_settings.value(QStringLiteral("order"), QStringLiteral("name")).toString(); }
    void setOrder(const QString &order) { set(QStringLiteral("order"), order); }
    bool hidden() const { return m_settings.value(QStringLiteral("hidden"), false).toBool(); }
    void setHidden(bool hidden) { set(QStringLiteral("hidden"), hidden); }

signals:
    void changed();

private:
    void set(const QString &key, const QVariant &value)
    {
        if (m_settings.value(key) == value)
            return;
        m_settings.setValue(key, value);
        emit changed();
    }

    QSettings m_settings{QStringLiteral("asteroid-files"), QStringLiteral("asteroid-files")};
};
