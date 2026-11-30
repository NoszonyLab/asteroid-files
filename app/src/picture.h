// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "path.h"

#include <QImage>
#include <QPointer>
#include <QProcess>
#include <QQuickItem>
#include <QTimer>

// A picture that files-decode decodes, drawn into the size of the item
class Picture : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString handle READ handle WRITE setHandle NOTIFY handleChanged)
    Q_PROPERTY(QString format READ format WRITE setFormat NOTIFY handleChanged)
    // reading, ready, broken, large, slow, refers, decoder or a problem
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(int sourceWidth READ sourceWidth NOTIFY changed)
    Q_PROPERTY(int sourceHeight READ sourceHeight NOTIFY changed)
    // Of what is drawn: it may be turned and smaller
    Q_PROPERTY(int pixelWidth READ pixelWidth NOTIFY changed)
    Q_PROPERTY(int pixelHeight READ pixelHeight NOTIFY changed)
    Q_PROPERTY(bool moves READ moves NOTIFY changed)
    // It would move, but is too long for that.
    Q_PROPERTY(bool cut READ cut NOTIFY changed)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)

public:
    static constexpr int Patience = 10000;

    explicit Picture(QQuickItem *parent = nullptr);
    ~Picture() override;

    QString handle() const { return m_handle; }
    void setHandle(const QString &handle);
    QString format() const { return m_format; }
    void setFormat(const QString &format);
    QString state() const { return m_state; }
    int sourceWidth() const { return m_sourceWidth; }
    int sourceHeight() const { return m_sourceHeight; }
    int pixelWidth() const { return m_frames.isEmpty() ? 0 : m_frames.first().image.width(); }
    int pixelHeight() const { return m_frames.isEmpty() ? 0 : m_frames.first().image.height(); }
    bool moves() const { return m_frames.size() > 1; }
    bool cut() const { return m_cut; }
    bool playing() const { return m_playing; }
    void setPlaying(bool playing);

    static void setDecoder(const QString &program);

signals:
    void handleChanged();
    void changed();
    void playingChanged();

protected:
    void componentComplete() override;
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *) override;

private:
    struct Shown
    {
        QImage image;
        int delay;
    };

    void start();
    void decode(Path::Fd fd);
    void stop();
    void take();
    void finish(const QString &state);
    void step();

    QString m_handle;
    QString m_format;
    QString m_state = QStringLiteral("reading");
    QProcess *m_process = nullptr;
    QTimer m_patience;
    QTimer m_step;
    QByteArray m_data;
    bool m_header = false;
    bool m_ended = false;
    bool m_cut = false;
    bool m_playing = true;
    int m_sourceWidth = 0;
    int m_sourceHeight = 0;
    qint64 m_bytes = 0;
    QList<Shown> m_incoming;
    QList<Shown> m_frames;
    int m_current = 0;
    bool m_textureStale = false;
    quint64 m_generation = 0;
};
