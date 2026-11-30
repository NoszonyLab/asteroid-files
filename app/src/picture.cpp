// SPDX-License-Identifier: GPL-3.0-or-later
#include "picture.h"
#include "frames.h"
#include "jobs.h"

#include <QQuickWindow>
#include <QSGImageNode>

#include <cstring>
#include <memory>
#include <unistd.h>

namespace {

QString s_decoder = QStringLiteral("/usr/libexec/files-decode");

constexpr qint64 MostBytes = Frames::MostMovingBytes + qint64(Frames::MostEdge) * Frames::MostEdge * 4;

}

Picture::Picture(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
    m_patience.setSingleShot(true);
    m_patience.setInterval(Patience);
    connect(&m_patience, &QTimer::timeout, this, [this] { finish(QStringLiteral("slow")); });
    m_step.setSingleShot(true);
    connect(&m_step, &QTimer::timeout, this, &Picture::step);
}

Picture::~Picture()
{
    stop();
}

void Picture::setDecoder(const QString &program)
{
    s_decoder = program;
}

void Picture::setHandle(const QString &handle)
{
    if (handle == m_handle)
        return;
    m_handle = handle;
    emit handleChanged();
    if (isComponentComplete())
        start();
}

void Picture::setFormat(const QString &format)
{
    if (format == m_format)
        return;
    m_format = format;
    emit handleChanged();
    if (isComponentComplete())
        start();
}

void Picture::setPlaying(bool playing)
{
    if (playing == m_playing)
        return;
    m_playing = playing;
    emit playingChanged();
    if (playing && moves())
        m_step.start(m_frames[m_current].delay);
    else
        m_step.stop();
}

void Picture::componentComplete()
{
    QQuickItem::componentComplete();
    start();
}

void Picture::stop()
{
    m_patience.stop();
    m_step.stop();
    if (m_process) {
        QProcess *process = m_process;
        m_process = nullptr;
        process->disconnect(this);
        // Without waiting for it here
        process->setParent(nullptr);
        connect(process, &QProcess::finished, process, &QObject::deleteLater);
        connect(process, &QProcess::errorOccurred, process, [process](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                process->deleteLater();
        });
        process->kill();
    }
}

void Picture::start()
{
    stop();
    ++m_generation;
    m_data.clear();
    m_incoming.clear();
    m_frames.clear();
    m_header = m_ended = m_cut = false;
    m_bytes = 0;
    m_current = 0;
    m_textureStale = true;
    m_state = QStringLiteral("reading");
    emit changed();
    update();
    if (m_handle.isEmpty() || m_format.isEmpty())
        return;
    const bool running = Jobs::run(this, [this, generation = m_generation, path = Path::raw(m_handle),
                                          svg = m_format == QLatin1String("SVG")]() -> Jobs::Done {
        struct stat st;
        auto problem = std::make_shared<Path::Problem>();
        auto fd = std::make_shared<Path::Fd>(Path::openRegular(path, &st, problem.get()));
        const bool large = fd->valid() && st.st_size > (svg ? Frames::MostSvgFile : Frames::MostFile);
        return [this, generation, problem, fd, large] {
            if (generation != m_generation)
                return;
            if (!fd->valid())
                finish(Path::word(*problem));
            else if (large)
                finish(QStringLiteral("large"));
            else
                decode(std::move(*fd));
        };
    });
    if (!running)
        finish(QStringLiteral("busy"));
}

void Picture::decode(Path::Fd fd)
{
    m_process = new QProcess(this);
    m_process->setProgram(s_decoder);
    m_process->setArguments({m_format.toLower()});
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    m_process->setStandardErrorFile(QProcess::nullDevice());
    m_process->setReadChannel(QProcess::StandardOutput);
    m_process->setWorkingDirectory(QStringLiteral("/"));
    m_process->setStandardInputFile(QProcess::nullDevice());
    const int input = fd.get();
    m_process->setChildProcessModifier([input] { dup2(input, STDIN_FILENO); });
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Picture::take);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(QStringLiteral("decoder"));
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        take();
        if (!m_process)
            return;
        if (m_ended && !m_incoming.isEmpty())
            finish(QStringLiteral("ready"));
        else if (status == QProcess::NormalExit && code == Frames::TooLarge)
            finish(QStringLiteral("large"));
        else if (status == QProcess::NormalExit && code == Frames::NoDecoder)
            finish(QStringLiteral("decoder"));
        else if (status == QProcess::NormalExit && code == Frames::Refers)
            finish(QStringLiteral("refers"));
        else
            finish(QStringLiteral("broken"));
    });
    m_patience.start();
    // The child has its copy of the file once it runs, which start() waits for.
    m_process->start(QIODevice::ReadOnly);
}

// What came, if it is what was agreed on
void Picture::take()
{
    if (!m_process)
        return;
    m_data += m_process->readAllStandardOutput();
    const auto bad = [this] { finish(QStringLiteral("broken")); };
    if (!m_header) {
        Frames::Header header;
        if (m_data.size() < qsizetype(sizeof header))
            return;
        memcpy(&header, m_data.constData(), sizeof header);
        if (header.magic != Frames::Magic)
            return bad();
        m_sourceWidth = int(qMin(header.sourceWidth, quint32(1000000)));
        m_sourceHeight = int(qMin(header.sourceHeight, quint32(1000000)));
        m_header = true;
        m_data.remove(0, sizeof header);
    }
    while (!m_ended) {
        Frames::Frame frame;
        if (m_data.size() < qsizetype(sizeof frame))
            return;
        memcpy(&frame, m_data.constData(), sizeof frame);
        if (frame.width == 0) {
            m_cut = frame.delay == 1;
            m_ended = true;
            m_data.clear();
            return;
        }
        if (frame.width > quint32(Frames::MostEdge) || frame.height == 0 || frame.height > quint32(Frames::MostEdge)
            || m_incoming.size() > Frames::MostFrames)
            return bad();
        const qsizetype bytes = qsizetype(frame.width) * frame.height * 4;
        if (m_data.size() < qsizetype(sizeof frame) + bytes)
            return;
        m_bytes += bytes;
        if (m_bytes > MostBytes)
            return bad();
        QImage image(int(frame.width), int(frame.height), QImage::Format_ARGB32_Premultiplied);
        if (image.isNull())
            return bad();
        for (int y = 0; y < image.height(); ++y)
            memcpy(image.scanLine(y), m_data.constData() + sizeof frame + qsizetype(y) * frame.width * 4, frame.width * 4);
        m_incoming.append({image, int(qBound(quint32(20), frame.delay, quint32(10000)))});
        m_data.remove(0, qsizetype(sizeof frame) + bytes);
    }
}

void Picture::finish(const QString &state)
{
    stop();
    m_state = state;
    if (state == QLatin1String("ready")) {
        m_frames = m_incoming;
        if (m_cut)
            m_frames.resize(1);
    }
    m_incoming.clear();
    m_data.clear();
    m_current = 0;
    m_textureStale = true;
    if (m_playing && moves())
        m_step.start(m_frames.first().delay);
    emit changed();
    update();
}

void Picture::step()
{
    if (!moves())
        return;
    m_current = (m_current + 1) % int(m_frames.size());
    m_textureStale = true;
    m_step.start(m_frames[m_current].delay);
    update();
}

QSGNode *Picture::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGImageNode *>(old);
    if (m_frames.isEmpty() || width() <= 0 || height() <= 0) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_textureStale = true;
    }
    if (m_textureStale) {
        node->setTexture(window()->createTextureFromImage(m_frames[m_current].image));
        m_textureStale = false;
    }
    node->setRect(boundingRect());
    node->setSourceRect(QRectF(QPointF(0, 0), node->texture()->textureSize()));
    return node;
}
