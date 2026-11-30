// SPDX-License-Identifier: GPL-3.0-or-later
// files-decode <format>: the picture on standard input as plain frames on standard output.
// A process of its own, so that a broken picture takes down nothing but this one.
#include "frames.h"

#include <QBuffer>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QXmlStreamReader>

#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

void limit(int resource, rlim_t value)
{
    const struct rlimit r = {value, value};
    setrlimit(resource, &r);
}

[[noreturn]] void leave(int code)
{
    _exit(code);
}

void put(const void *data, size_t size)
{
    const char *p = static_cast<const char *>(data);
    while (size > 0) {
        const ssize_t n = write(STDOUT_FILENO, p, size);
        if (n <= 0)
            leave(Frames::Broken);
        p += n;
        size -= size_t(n);
    }
}

void put(const QImage &image, int delay)
{
    const QImage plain = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (plain.isNull())
        leave(Frames::TooLarge);
    const Frames::Frame frame = {quint32(plain.width()), quint32(plain.height()), quint32(qBound(20, delay, 10000))};
    put(&frame, sizeof frame);
    for (int y = 0; y < plain.height(); ++y)
        put(plain.constScanLine(y), size_t(plain.width()) * 4);
}

QSize within(QSize size, int edge)
{
    if (size.width() <= edge && size.height() <= edge)
        return size;
    return size.scaled(edge, edge, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
}

// QtSvg opens the files that a picture names, whatever they are.
bool refersToFiles(const QByteArray &svg)
{
    QXmlStreamReader xml(svg);
    // Prefixes do not matter here, nor whether they are declared.
    xml.setNamespaceProcessing(false);
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::ProcessingInstruction:
        case QXmlStreamReader::DTD:
            if (xml.tokenType() == QXmlStreamReader::ProcessingInstruction || !xml.entityDeclarations().isEmpty())
                return true;
            break;
        case QXmlStreamReader::StartElement: {
            // A link is not followed.
            if (xml.qualifiedName() == QLatin1String("a"))
                break;
            const auto attributes = xml.attributes();
            for (const QXmlStreamAttribute &attribute : attributes) {
                if (attribute.qualifiedName().endsWith(QLatin1String("href"), Qt::CaseInsensitive)
                    && !attribute.value().trimmed().startsWith(QLatin1Char('#')))
                    return true;
            }
            break;
        }
        default:
            break;
        }
    }
    return false;
}

void quiet(QtMsgType, const QMessageLogContext &, const QString &) {}

}

int main(int argc, char **argv)
{
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
    limit(RLIMIT_CORE, 0);
    // It writes no files; what tries to, such as the cache of the fonts, gets an error.
    limit(RLIMIT_FSIZE, 0);
    signal(SIGXFSZ, SIG_IGN);
    limit(RLIMIT_CPU, 12);
#ifndef TESTING_WITH_SANITIZER
    limit(RLIMIT_AS, rlim_t(sizeof(void *) == 4 ? 512 : 1024) << 20);
#endif
    setpriority(PRIO_PROCESS, 0, 10);
    // The first to go when memory is short
    const int oom = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
    if (oom >= 0) {
        if (write(oom, "1000", 4) != 4) {
            // No matter
        }
        close(oom);
    }

    qInstallMessageHandler(quiet);
    // SVG needs fonts.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qunsetenv("QT_QPA_PLATFORMTHEME");
    QGuiApplication app(argc, argv);
    if (argc != 2)
        leave(Frames::Broken);
    const QByteArray format = QByteArray(argv[1]).toLower();
    static const QList<QByteArray> allowed = {"png", "jpeg", "gif", "webp", "bmp", "svg"};
    if (!allowed.contains(format) || !QImageReader::supportedImageFormats().contains(format))
        leave(Frames::NoDecoder);

    struct stat st;
    QFile file;
    if (fstat(STDIN_FILENO, &st) != 0 || !S_ISREG(st.st_mode) || lseek(STDIN_FILENO, 0, SEEK_SET) != 0
        || !file.open(STDIN_FILENO, QIODevice::ReadOnly))
        leave(Frames::Broken);
    if (st.st_size > (format == "svg" ? Frames::MostSvgFile : Frames::MostFile))
        leave(Frames::TooLarge);

    // What is looked through is what is drawn, even if the file changes.
    QBuffer buffer;
    if (format == "svg") {
        buffer.setData(file.read(Frames::MostSvgFile));
        if (!buffer.data().trimmed().startsWith('<') && !buffer.data().startsWith("\xef\xbb\xbf"))
            leave(Frames::Broken);
        if (refersToFiles(buffer.data()))
            leave(Frames::Refers);
        buffer.open(QIODevice::ReadOnly);
    }

    QImageReader::setAllocationLimit(160);
    QImageReader reader(format == "svg" ? static_cast<QIODevice *>(&buffer) : &file, format);
    reader.setAutoDetectImageFormat(false);
    reader.setDecideFormatFromContent(false);
    reader.setAutoTransform(true);
    QSize size = reader.size();
    if (format == "gif" && size.isValid()) {
        // The whole canvas is kept, whatever the frames measure.
        unsigned char head[10] = {};
        if (pread(STDIN_FILENO, head, sizeof head, 0) == ssize_t(sizeof head))
            size = size.expandedTo(QSize(head[6] | head[7] << 8, head[8] | head[9] << 8));
    }
    if (!size.isValid() || size.isEmpty())
        leave(Frames::Broken);
    const qint64 pixels = qint64(size.width()) * size.height();
    const bool moves = reader.supportsAnimation();
    if (format != "svg"
        && (size.width() > Frames::MostSourceEdge || size.height() > Frames::MostSourceEdge
            || pixels > (moves && format == "gif" ? Frames::MostMovingPixels : Frames::MostPixels)))
        leave(Frames::TooLarge);

    const Frames::Header header = {Frames::Magic, quint32(size.width()), quint32(size.height())};
    const Frames::Frame end = {0, 0, 0};

    if (!moves) {
        const QSize wanted = format == "svg" ? size.scaled(900, 900, Qt::KeepAspectRatio).expandedTo(QSize(1, 1))
                                             : within(size, Frames::MostEdge);
        if (wanted != size)
            reader.setScaledSize(wanted);
        const QImage image = reader.read();
        if (image.isNull())
            leave(Frames::Broken);
        put(&header, sizeof header);
        put(image, 100);
        put(&end, sizeof end);
        leave(Frames::Good);
    }

    // The first frame in full, for a picture that turns out to be still; then the rest small
    QImage first = reader.read();
    if (first.isNull())
        leave(Frames::Broken);
    int delay = reader.nextImageDelay();
    QImage second = pixels <= Frames::MostMovingPixels ? reader.read() : QImage();
    put(&header, sizeof header);
    if (second.isNull()) {
        const QSize wanted = within(first.size(), Frames::MostEdge);
        put(wanted == first.size() ? first : first.scaled(wanted, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), 100);
        put(&end, sizeof end);
        leave(Frames::Good);
    }
    const QSize small = within(first.size(), Frames::MostMovingEdge);
    const qint64 bytes = qint64(small.width()) * small.height() * 4;
    const auto shrink = [&small](const QImage &image) {
        return image.size() == small ? image : image.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    put(shrink(first), delay);
    first = QImage();
    qint64 total = bytes;
    int frames = 1;
    while (!second.isNull()) {
        total += bytes;
        if (total > Frames::MostMovingBytes || ++frames > Frames::MostFrames) {
            const Frames::Frame cut = {0, 0, 1};
            put(&cut, sizeof cut);
            leave(Frames::Good);
        }
        put(shrink(second), reader.nextImageDelay());
        second = reader.read();
    }
    put(&end, sizeof end);
    leave(Frames::Good);
}
