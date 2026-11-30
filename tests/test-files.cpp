// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions.h"
#include "changes.h"
#include "directory.h"
#include "filedetails.h"
#include "frames.h"
#include "jobs.h"
#include "package.h"
#include "picture.h"
#include "places.h"
#include "textfile.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>
#include <zlib.h>

namespace {

QByteArray crc(const QByteArray &data)
{
    const quint32 value = quint32(crc32(0, reinterpret_cast<const Bytef *>(data.constData()), uInt(data.size())));
    QByteArray out(4, 0);
    for (int i = 0; i < 4; ++i)
        out[i] = char(value >> (24 - 8 * i));
    return out;
}

QByteArray big(quint32 v)
{
    QByteArray out(4, 0);
    for (int i = 0; i < 4; ++i)
        out[i] = char(v >> (24 - 8 * i));
    return out;
}

// A header that promises a lot
QByteArray pngOf(quint32 width, quint32 height)
{
    const QByteArray header = "IHDR" + big(width) + big(height) + QByteArray("\x08\x06\x00\x00\x00", 5);
    return QByteArray("\x89PNG\r\n\x1a\n") + big(13) + header + crc(header) + big(0) + "IDAT" + crc("IDAT");
}

// A picture that moves: each frame is one colour of a table of two
QByteArray gifOf(int width, int height, int frames)
{
    QByteArray out = "GIF89a";
    const auto word = [&out](int v) { out += char(v & 255); out += char(v >> 8); };
    word(width);
    word(height);
    out += QByteArray("\x80\x00\x00\xff\x00\x00\x00\xff\x00", 9);
    for (int f = 0; f < frames; ++f) {
        out += QByteArray("\x21\xf9\x04\x00\x05\x00\x00\x00", 8);
        out += ',';
        word(0);
        word(0);
        word(width);
        word(height);
        out += char(0);
        // Codes of three bits, a clear before each pixel
        out += char(2);
        QByteArray bits;
        int held = 0, count = 0;
        const auto put = [&](int code) {
            held |= code << count;
            count += 3;
            while (count >= 8) {
                bits += char(held & 255);
                held >>= 8;
                count -= 8;
            }
        };
        for (int i = 0; i < width * height; ++i) {
            put(4);
            put(f % 2);
        }
        put(5);
        if (count > 0)
            bits += char(held);
        for (qsizetype i = 0; i < bits.size(); i += 255) {
            const QByteArray block = bits.mid(i, 255);
            out += char(block.size());
            out += block;
        }
        out += char(0);
    }
    return out + ';';
}

QByteArray gzip(const QByteArray &in)
{
    z_stream z = {};
    deflateInit2(&z, 9, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY);
    QByteArray out(qsizetype(deflateBound(&z, uLong(in.size()))), 0);
    z.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(in.constData()));
    z.avail_in = uInt(in.size());
    z.next_out = reinterpret_cast<Bytef *>(out.data());
    z.avail_out = uInt(out.size());
    deflate(&z, Z_FINISH);
    out.truncate(qsizetype(z.total_out));
    deflateEnd(&z);
    return out;
}

QByteArray tarOf(const QByteArray &name, const QByteArray &data)
{
    QByteArray header(512, 0);
    header.replace(0, name.size(), name);
    header.replace(124, 11, QByteArray::number(data.size(), 8).rightJustified(11, '0'));
    header[156] = '0';
    header.replace(257, 5, "ustar");
    QByteArray out = header + data;
    out.resize((out.size() + 511) / 512 * 512, 0);
    return out + QByteArray(1024, 0);
}

QByteArray arMember(const QByteArray &name, const QByteArray &data)
{
    return name.leftJustified(16, ' ') + QByteArray("0").leftJustified(12, ' ') + QByteArray("0").leftJustified(6, ' ')
        + QByteArray("0").leftJustified(6, ' ') + QByteArray("100644").leftJustified(8, ' ')
        + QByteArray::number(data.size()).leftJustified(10, ' ') + "`\n" + data + (data.size() % 2 ? "\n" : "");
}

QByteArray ipkOf(const QByteArray &controlTar)
{
    return "!<arch>\n" + arMember("debian-binary", "2.0\n") + arMember("control.tar.gz", gzip(controlTar))
        + arMember("data.tar.zst", "whatever");
}

}

class TestFiles : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QByteArray path(const QByteArray &name) const { return m_dir.path().toUtf8() + '/' + name; }

    QByteArray write(const QByteArray &name, const QByteArray &data)
    {
        const QByteArray p = path(name);
        const int fd = open(p.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        Q_ASSERT(fd >= 0);
        qsizetype done = 0;
        while (done < data.size())
            done += ::write(fd, data.constData() + done, size_t(data.size() - done));
        close(fd);
        return p;
    }

    QString stateOf(const QByteArray &file, const QString &format, Picture *picture, int wait = 20000)
    {
        picture->setFormat(format);
        picture->setHandle(Path::handle(file));
        static_cast<QQmlParserStatus *>(picture)->classBegin();
        static_cast<QQmlParserStatus *>(picture)->componentComplete();
        QElapsedTimer timer;
        timer.start();
        while (picture->state() == "reading" && timer.elapsed() < wait)
            QTest::qWait(5);
        return picture->state();
    }

    QString stateOf(const QByteArray &file, const QString &format)
    {
        Picture picture;
        return stateOf(file, format, &picture);
    }

private slots:
    void init() { Picture::setDecoder(QStringLiteral(DECODER)); }

    // Names

    void handlesKeepEveryByte()
    {
        QByteArray all = "/";
        for (int i = 1; i < 256; ++i) {
            if (i != '/')
                all += char(i);
        }
        QCOMPARE(Path::raw(Path::handle(all)), all);
        const QString handle = Path::handle(all);
        for (const QChar c : handle)
            QVERIFY(c.unicode() > 0x20 && c.unicode() < 0x7f);
    }

    void namesAreShownSafely_data()
    {
        QTest::addColumn<QByteArray>("name");
        QTest::addColumn<QString>("text");
        QTest::newRow("plain") << QByteArray("zażółć.txt") << QStringLiteral("zażółć.txt");
        QTest::newRow("line") << QByteArray("a\nb\tc\x7f") << QStringLiteral("a␊b␉c␡");
        QTest::newRow("invalid") << QByteArray("a\xff\xc3(b") << QStringLiteral("a\\xff\\xc3(b");
        QTest::newRow("overlong") << QByteArray("\xc0\xaf") << QStringLiteral("\\xc0\\xaf");
        QTest::newRow("surrogate") << QByteArray("\xed\xa0\x80") << QStringLiteral("\\xed\\xa0\\x80");
        QTest::newRow("cut") << QByteArray("a\xe2\x82") << QStringLiteral("a\\xe2\\x82");
        QTest::newRow("override") << QByteArray("a\u202Egpj.exe") << QStringLiteral("a\uFFFDgpj.exe");
        QTest::newRow("isolate") << QByteArray("\u2066x\u2069") << QStringLiteral("\uFFFDx\uFFFD");
        QTest::newRow("zero width") << QByteArray("a\u200Bb\uFEFF") << QStringLiteral("a\uFFFDb\uFFFD");
        QTest::newRow("hebrew") << QByteArray("שלום.txt") << QStringLiteral("שלום.txt");
        QTest::newRow("marks") << QByteArray("a\u0301\u0301\u0301\u0301\u0301\u0301b") << QStringLiteral("a\u0301\u0301\u0301b");
        QTest::newRow("emoji") << QByteArray("📁") << QStringLiteral("📁");
        QTest::newRow("separator") << QByteArray("a\u2028b") << QStringLiteral("a\uFFFDb");
    }

    void namesAreShownSafely()
    {
        QFETCH(QByteArray, name);
        QFETCH(QString, text);
        QCOMPARE(Path::shown(name), text);
    }

    void paths()
    {
        QCOMPARE(Path::name("/a/b"), QByteArray("b"));
        QCOMPARE(Path::name("/"), QByteArray("/"));
        QCOMPARE(Path::parent("/a"), QByteArray("/"));
        QCOMPARE(Path::parent("/a/b"), QByteArray("/a"));
        QCOMPARE(Path::join("/", "a"), QByteArray("/a"));
        QCOMPARE(Path::join("/a", "b"), QByteArray("/a/b"));
    }

    // Opening

    void onlyFilesAreOpened()
    {
        struct stat st;
        Path::Problem problem;
        const QByteArray pipe = path("pipe");
        QCOMPARE(mkfifo(pipe.constData(), 0600), 0);
        QVERIFY(!Path::openRegular(pipe, &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Special);

        const QByteArray socketPath = path("socket");
        const int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        struct sockaddr_un address = {};
        address.sun_family = AF_UNIX;
        qstrncpy(address.sun_path, socketPath.constData(), sizeof address.sun_path);
        QCOMPARE(bind(s, reinterpret_cast<sockaddr *>(&address), sizeof address), 0);
        QVERIFY(!Path::openRegular(socketPath, &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Special);
        close(s);

        QVERIFY(!Path::openRegular("/dev/zero", &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Special);
        const QByteArray link = path("to-zero");
        QCOMPARE(symlink("/dev/zero", link.constData()), 0);
        QVERIFY(!Path::openRegular(link, &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Special);

        QVERIFY(!Path::openRegular("/proc/self/status", &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Kernel);
        QVERIFY(!Path::openRegular("/sys/kernel/mm/transparent_hugepage/enabled", &st, &problem).valid());
        QVERIFY(problem == Path::Problem::Kernel || problem == Path::Problem::Gone);

        const QByteArray loop = path("loop");
        QCOMPARE(symlink("loop", loop.constData()), 0);
        QVERIFY(!Path::openRegular(loop, &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Loop);
        QVERIFY(!Path::openRegular(path("not-there"), &st, &problem).valid());
        QCOMPARE(problem, Path::Problem::Gone);

        const QByteArray file = write("bad\xff name", "x");
        QVERIFY(Path::openRegular(file, &st, &problem).valid());
        if (geteuid() != 0) {
            chmod(file.constData(), 0);
            QVERIFY(!Path::openRegular(file, &st, &problem).valid());
            QCOMPARE(problem, Path::Problem::Denied);
        }
    }

    // Folders

    void orders()
    {
        std::vector<Entry> entries;
        const auto add = [&entries](const char *name, qint64 size, qint64 time, Entry::Type type = Entry::File) {
            Entry e;
            e.name = name;
            e.size = size;
            e.modified = time;
            e.type = type;
            entries.push_back(e);
        };
        add("b10", 1, 5);
        add("b9", 3, 4);
        add("A", 2, 9);
        add(".hidden", 9, 9);
        add("zfolder", 0, 1, Entry::Folder);
        add("b010", 1, 5);
        const auto names = [&entries](const std::vector<int> &rows) {
            QByteArray out;
            for (const int i : rows)
                out += entries[size_t(i)].name + ' ';
            return out;
        };
        QCOMPARE(names(arrange(entries, Order::Name, false)), QByteArray("zfolder A b9 b010 b10 "));
        QCOMPARE(names(arrange(entries, Order::Newest, false)), QByteArray("zfolder A b010 b10 b9 "));
        QCOMPARE(names(arrange(entries, Order::Largest, false)), QByteArray("zfolder b9 A b010 b10 "));
        QCOMPARE(arrange(entries, Order::Name, true).size(), size_t(6));
        const std::atomic<bool> cancelled(true);
        QVERIFY(arrange(entries, Order::Name, true, &cancelled).empty());
    }

    void oddThings()
    {
        const QByteArray odd = path("odd");
        mkdir(odd.constData(), 0755);
        write("odd/file", "12345");
        write("odd/new\nline\xfe", "");
        symlink("file", (odd + "/good-link").constData());
        symlink("nowhere", (odd + "/broken-link").constData());
        symlink("self", (odd + "/self").constData());
        symlink(".", (odd + "/here").constData());
        mkfifo((odd + "/pipe").constData(), 0600);
        symlink("/dev/null", (odd + "/null").constData());
        const Listing listing = list(odd, nullptr, nullptr);
        QCOMPARE(listing.problem, Path::Problem::None);
        QCOMPARE(listing.entries.size(), size_t(8));
        for (const Entry &e : listing.entries) {
            if (e.name == "good-link")
                QVERIFY(e.link && e.type == Entry::File && e.size == 5);
            else if (e.name == "broken-link" || e.name == "self")
                QVERIFY(e.link && e.type == Entry::Link);
            else if (e.name == "here")
                QVERIFY(e.link && e.type == Entry::Folder);
            else if (e.name == "pipe")
                QCOMPARE(e.type, Entry::Pipe);
            else if (e.name == "null")
                QCOMPARE(e.type, Entry::Device);
        }
        // A folder that leads to itself does not make the path longer.
        QCOMPARE(list(odd + "/here/here/here", nullptr, nullptr).path, odd);
        QCOMPARE(list(odd + "/file", nullptr, nullptr).problem, Path::Problem::NotDirectory);
        QCOMPARE(list(odd + "/pipe", nullptr, nullptr).problem, Path::Problem::NotDirectory);
        QCOMPARE(list(odd + "/self", nullptr, nullptr).problem, Path::Problem::Loop);
        QCOMPARE(list(path("none"), nullptr, nullptr).problem, Path::Problem::Gone);
        if (geteuid() != 0) {
            const QByteArray closed = path("closed");
            mkdir(closed.constData(), 0);
            QCOMPARE(list(closed, nullptr, nullptr).problem, Path::Problem::Denied);
        }
        Listing all = list(odd, nullptr, nullptr, 3);
        QVERIFY(all.more);
        QCOMPARE(all.entries.size(), size_t(3));
    }

    void directoryFollows()
    {
        const QByteArray folder = path("follow");
        mkdir(folder.constData(), 0755);
        write("follow/one", "1");
        write("follow/.two", "22");
        Directory directory;
        directory.setPath(Path::handle(folder));
        QCOMPARE(directory.state(), QStringLiteral("reading"));
        QTRY_COMPARE(directory.state(), QStringLiteral("ready"));
        QCOMPARE(directory.count(), 1);
        QCOMPARE(directory.hiddenCount(), 1);
        directory.setShowHidden(true);
        QTRY_COMPARE(directory.count(), 2);
        directory.setOrder(QStringLiteral("largest"));
        QTRY_COMPARE(directory.data(directory.index(0), Directory::NameRole).toString(), QStringLiteral(".two"));
        QCOMPARE(directory.rowOf(Path::handle(folder + "/one")), 1);
        QCOMPARE(directory.handleAt(1), Path::handle(folder + "/one"));
        QCOMPARE(directory.handleAt(2), QString());

        directory.setActive(true);
        QSignalSpy reset(&directory, &QAbstractItemModel::modelReset);
        write("follow/three", "333");
        QTRY_COMPARE_WITH_TIMEOUT(directory.count(), 3, 8000);
        const auto resets = reset.size();
        QTest::qWait(3500);
        QCOMPARE(reset.size(), resets); // nothing changed, nothing is read

        unlink((folder + "/one").constData());
        unlink((folder + "/.two").constData());
        unlink((folder + "/three").constData());
        rmdir(folder.constData());
        QTRY_COMPARE_WITH_TIMEOUT(directory.state(), QStringLiteral("gone"), 8000);
        QCOMPARE(directory.count(), 0);
    }

    // Order and hidden files are changed while the folder is read.
    void directoryChangesWhileReading()
    {
        const QByteArray folder = path("many");
        mkdir(folder.constData(), 0755);
        for (int i = 0; i < 2000; ++i)
            write("many/" + QByteArray(i % 2 ? "." : "") + "f" + QByteArray::number(i), QByteArray(i % 7, 'x'));
        Directory directory;
        directory.setPath(Path::handle(folder));
        directory.setOrder(QStringLiteral("largest"));
        directory.setShowHidden(true);
        directory.refresh();
        QTRY_COMPARE(directory.count(), 2000);
        QTest::qWait(300);
        QCOMPARE(directory.count(), 2000);
        QVERIFY(directory.data(directory.index(0), Directory::DetailRole).toString().startsWith("6 B"));
        directory.refresh();
        directory.setOrder(QStringLiteral("name"));
        QTRY_COMPARE(directory.data(directory.index(0), Directory::NameRole).toString(), QStringLiteral(".f1"));
    }

    void hugeDirectoryDoesNotFreeze()
    {
        const QByteArray folder = path("huge");
        mkdir(folder.constData(), 0755);
        const int fd = open(folder.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        for (int i = 0; i < 100100; ++i) {
            const int f = openat(fd, ("file " + QByteArray::number(i)).constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
            QVERIFY(f >= 0);
            close(f);
        }
        close(fd);
        Directory directory;
        QElapsedTimer beat;
        qint64 longest = 0;
        QTimer timer;
        connect(&timer, &QTimer::timeout, this, [&] {
            longest = qMax(longest, beat.restart());
        });
        beat.start();
        timer.start(1);
        directory.setPath(Path::handle(folder));
        QTRY_COMPARE_WITH_TIMEOUT(directory.state(), QStringLiteral("ready"), 120000);
        QCOMPARE(directory.count(), Listing::Most);
        QVERIFY(directory.more());
        directory.setOrder(QStringLiteral("newest"));
        QTest::qWait(1500);
        qInfo("100000 entries: the app was busy for at most %lld ms", longest);
#ifndef TESTING_WITH_SANITIZER
        QVERIFY(longest < 200);
#endif
        // Closed while it is read
        {
            Directory other;
            other.setPath(Path::handle(folder));
            QTest::qWait(5);
        }
        QTRY_VERIFY_WITH_TIMEOUT(Jobs::running() == 0, 60000);
    }

    // Texts

    void textPiecesAreTheWholeText_data()
    {
        QTest::addColumn<QByteArray>("data");
        QByteArray lines;
        for (int i = 0; i < 20000; ++i)
            lines += "Line ąę " + QByteArray::number(i) + "\n";
        QTest::newRow("lines") << lines;
        QTest::newRow("no end") << lines.chopped(1);
        QTest::newRow("empty lines") << QByteArray(200000, '\n');
        QTest::newRow("one line") << QByteArray("ż").repeated(150001);
        QTest::newRow("one line of four bytes") << "a" + QByteArray("📁").repeated(60000);
        QTest::newRow("exactly a piece") << QByteArray(TextFile::PieceBytes, 'x');
        QTest::newRow("ends with a break") << QByteArray(TextFile::PieceBytes - 1, 'x') + "\n";
    }

    void textPiecesAreTheWholeText()
    {
        QFETCH(QByteArray, data);
        struct stat st;
        Path::Problem problem;
        Path::Fd fd = Path::openRegular(write("text", data), &st, &problem);
        const TextFile text(std::move(fd), st);
        QCOMPARE(text.encoding(), TextFile::Encoding::Utf8);
        qint64 at = text.start();
        QString joined;
        int pieces = 0;
        for (;;) {
            const TextFile::Piece piece = text.read(at);
            QVERIFY(piece.next > at || piece.end);
            QVERIFY(piece.rows.size() <= TextFile::PieceRows + TextFile::PieceBytes / TextFile::RowLength * 2 + 1);
            for (const QString &row : piece.rows) {
                QVERIFY(row.size() <= TextFile::RowLength);
                QVERIFY(!row.contains(QChar::ReplacementCharacter));
                joined += row;
            }
            at = piece.next;
            QVERIFY(++pieces < 1000);
            if (piece.end)
                break;
        }
        QCOMPARE(at, qint64(data.size()));
        QCOMPARE(joined, QString::fromUtf8(data).remove(QLatin1Char('\n')));
    }

    void textEncodings()
    {
        const auto read = [this](const QByteArray &data, TextFile::Encoding *encoding) {
            struct stat st;
            Path::Problem problem;
            Path::Fd fd = Path::openRegular(write("encoded", data), &st, &problem);
            const TextFile text(std::move(fd), st);
            *encoding = text.encoding();
            return text.read(text.start()).rows;
        };
        TextFile::Encoding encoding;
        QCOMPARE(read("\xef\xbb\xbfhallo\r\nżółw", &encoding), QStringList({"hallo", "żółw"}));
        QCOMPARE(read(QByteArray("\xff\xfe" "a\0\n\0\x7c\x01", 8), &encoding), QStringList({"a", "ż"}));
        QCOMPARE(encoding, TextFile::Encoding::Utf16LE);
        QCOMPARE(read(QByteArray("\xfe\xff\0a\0\n\x01\x7c", 8), &encoding), QStringList({"a", "ż"}));
        QCOMPARE(encoding, TextFile::Encoding::Utf16BE);
        QCOMPARE(read("na\xefve", &encoding), QStringList({"naïve"}));
        QCOMPARE(encoding, TextFile::Encoding::Latin1);
        QCOMPARE(read("a\tb\x1b[31m\u202E", &encoding), QStringList({"a   b␛[31m\uFFFD"}));
        // Wide UTF-16 over the end of a piece
        QByteArray wide = "\xff\xfe" "x";
        wide += '\0';
        for (int i = 0; i < 40000; ++i)
            wide += QByteArray("\x3d\xd8\xc1\xdc", 4);
        struct stat st;
        Path::Problem problem;
        Path::Fd fd = Path::openRegular(write("wide", wide), &st, &problem);
        const TextFile text(std::move(fd), st);
        qint64 at = text.start();
        QString joined;
        for (;;) {
            const TextFile::Piece piece = text.read(at);
            joined += piece.rows.join(QString());
            at = piece.next;
            if (piece.end)
                break;
        }
        QCOMPARE(joined, QLatin1Char('x') + QString::fromUtf8("📁").repeated(40000));
    }

    void textWindow()
    {
        QByteArray data;
        for (int i = 0; i < 60000; ++i)
            data += "Row number " + QByteArray::number(i) + " of a long file\n";
        const QByteArray file = write("long.txt", data);
        TextModel model;
        model.setHandle(Path::handle(file));
        QTRY_COMPARE(model.state(), QStringLiteral("ready"));
        QVERIFY(model.atStart());
        const auto first = [&model] { return model.data(model.index(0), Qt::DisplayRole).toString(); };
        const auto last = [&model] { return model.data(model.index(model.rowCount() - 1), Qt::DisplayRole).toString(); };
        QCOMPARE(first(), QStringLiteral("Row number 0 of a long file"));
        int most = 0;
        for (int i = 0; i < 200 && !model.atEnd(); ++i) {
            const QString before = last();
            model.later();
            model.later(); // one at a time
            QTRY_VERIFY(last() != before);
            most = qMax(most, model.rowCount());
        }
        QVERIFY(model.atEnd());
        QVERIFY(!model.atStart());
        QCOMPARE(last(), QStringLiteral("Row number 59999 of a long file"));
        QVERIFY(most < 12000);
        for (int i = 0; i < 200 && !model.atStart(); ++i) {
            const QString before = first();
            model.earlier();
            QTRY_VERIFY(first() != before);
        }
        QCOMPARE(first(), QStringLiteral("Row number 0 of a long file"));
        QCOMPARE(model.placeOf(0), 0.0);
        QVERIFY(!model.atEnd());

        // Shortened and gone while it is shown
        QCOMPARE(truncate(file.constData(), 100), 0);
        unlink(file.constData());
        for (int i = 0; i < 10; ++i) {
            model.later();
            QTest::qWait(20);
        }
        QVERIFY(model.fileChanged());
        QVERIFY(model.atEnd());
        model.reload();
        QTRY_COMPARE(model.state(), QStringLiteral("gone"));
        QCOMPARE(model.rowCount(), 0);
    }

    // What is in a file

    void recognizes()
    {
        const auto kind = [](const QByteArray &head, const QByteArray &name = "x") {
            QString format;
            const QString k = FileDetails::recognize(head, name, &format);
            return k + ' ' + format;
        };
        QCOMPARE(kind("hello\n"), QStringLiteral("text "));
        QCOMPARE(kind("BM is a company"), QStringLiteral("text "));
        QCOMPARE(kind("\x89PNG\r\n\x1a\n"), QStringLiteral("picture PNG"));
        QCOMPARE(kind("GIF89a"), QStringLiteral("picture GIF"));
        QCOMPARE(kind("RIFF....WEBP"), QStringLiteral("picture WebP"));
        QCOMPARE(kind("XXXX....WEBP"), QStringLiteral("text "));
        QCOMPARE(kind("\n<svg xmlns='x'/>"), QStringLiteral("picture SVG"));
        QCOMPARE(kind("<?xml?><!-- --><svg/>", "a.SVG"), QStringLiteral("picture SVG"));
        QCOMPARE(kind("<?xml?><!-- --><svg/>", "a.xml"), QStringLiteral("text "));
        QCOMPARE(kind("\x7f" "ELF\x01"), QStringLiteral("data ELF"));
        QCOMPARE(kind(QByteArray("a\0b", 3)), QStringLiteral("data "));
        QCOMPARE(kind("....ftypmp42"), QStringLiteral("media MP4"));
        QCOMPARE(kind("OggS"), QStringLiteral("media Ogg"));
    }

    void details()
    {
        const auto look = [](const QByteArray &p) { return FileDetails::look(p); };
        QCOMPARE(look(write("e", "")).kind, QStringLiteral("empty"));
        QCOMPARE(look(path("nope")).kind, QStringLiteral("gone"));
        QCOMPARE(look("/dev/null").kind, QStringLiteral("device"));
        QCOMPARE(look("/proc/version").kind, QStringLiteral("kernel"));
        QCOMPARE(look(m_dir.path().toUtf8()).kind, QStringLiteral("folder"));
        const QByteArray pipe = path("pipe2");
        mkfifo(pipe.constData(), 0600);
        QCOMPARE(look(pipe).kind, QStringLiteral("pipe"));
        const auto data = look(write("bin", QByteArray("\0\1\2\xff", 4).repeated(100)));
        QCOMPARE(data.kind, QStringLiteral("data"));
        QCOMPARE(data.hex.size(), 16);
        QCOMPARE(data.hex.first(), QStringLiteral("00 01 02 ff 00 01 02 ff"));
        FileDetails file;
        file.setHandle(Path::handle(path("bin")));
        QTRY_VERIFY(file.ready());
        QCOMPARE(file.size(), QStringLiteral("400 B"));
        QCOMPARE(file.rights(), QStringLiteral("rw-r--r--"));
    }

    void packages()
    {
        const QByteArray control = "Package: demo\nVersion: 1.0\nDescription: One\n Two\n .\n\x1b[31m\nDepends: a, b\n";
        auto found = FileDetails::look(write("a.ipk", ipkOf(tarOf("./control", control))));
        QCOMPARE(found.kind, QStringLiteral("package"));
        QCOMPARE(found.packageProblem, QString());
        QCOMPARE(found.fields.size(), 4);
        QCOMPARE(found.fields[2].toMap()["value"].toString(), QStringLiteral("One\nTwo\n"));
        QCOMPARE(FileDetails::look(write("b.ipk", ipkOf(tarOf("other", control)))).packageProblem, QStringLiteral("broken"));
        QCOMPARE(FileDetails::look(write("c.ipk", "!<arch>\n" + arMember("debian-binary", "2.0\n") + arMember("control.tar.xz", "x")))
                     .packageProblem, QStringLiteral("compression"));
        // Unpacks to a lot
        QByteArray bomb = tarOf("./control", QByteArray(40000, 'a'));
        bomb = QByteArray(512, 0).replace(0, 1, "x").replace(124, 11, "00777777777") + QByteArray(64 << 20, 0);
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(FileDetails::look(write("bomb.ipk", ipkOf(bomb))).packageProblem, QStringLiteral("broken"));
        QVERIFY(timer.elapsed() < 5000);
        // Whatever byte is wrong
        const QByteArray good = ipkOf(tarOf("./control", control));
        QRandomGenerator random(1);
        for (int i = 0; i < 2000; ++i) {
            QByteArray bad = good;
            for (int k = 0; k < 4; ++k)
                bad[random.bounded(int(bad.size()))] = char(random.bounded(256));
            bad.truncate(random.bounded(int(bad.size()) + 1));
            FileDetails::look(write("fuzz.ipk", bad));
        }
        QByteArray tooMany;
        for (int i = 0; i < 1000; ++i)
            tooMany += "F" + QByteArray::number(i) + ": x\n";
        QCOMPARE(Package::parse(tooMany).size(), 60);
    }

    // Pictures

    void picturesAreDecoded()
    {
        QImage image(300, 200, QImage::Format_RGB32);
        image.fill(Qt::red);
        for (const char *format : {"png", "jpeg", "bmp", "webp"}) {
            const QByteArray file = path(QByteArray("p.") + format);
            QVERIFY2(image.save(QString::fromUtf8(file), format), format);
            Picture picture;
            QCOMPARE(stateOf(file, QString::fromLatin1(format).toUpper(), &picture), QStringLiteral("ready"));
            QCOMPARE(picture.pixelWidth(), 300);
            QCOMPARE(picture.sourceHeight(), 200);
            QVERIFY(!picture.moves());
        }
        Picture svg;
        QCOMPARE(stateOf(write("p.svg", "<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10'>"
                                        "<text y='9'>ab</text></svg>"), "SVG", &svg), QStringLiteral("ready"));
        QCOMPARE(svg.pixelWidth(), 900);
        // Larger than a texture may be
        QImage wide(5000, 100, QImage::Format_RGB32);
        wide.fill(Qt::blue);
        const QByteArray file = path("wide.png");
        QVERIFY(wide.save(QString::fromUtf8(file)));
        Picture small;
        QCOMPARE(stateOf(file, "PNG", &small), QStringLiteral("ready"));
        QCOMPARE(small.pixelWidth(), Frames::MostEdge);
        QCOMPARE(small.sourceWidth(), 5000);
    }

    void picturesMove()
    {
        Picture picture;
        QCOMPARE(stateOf(write("m.gif", gifOf(40, 30, 5)), "GIF", &picture), QStringLiteral("ready"));
        QVERIFY(picture.moves());
        QVERIFY(!picture.cut());
        Picture still;
        QCOMPARE(stateOf(write("s.gif", gifOf(40, 30, 1)), "GIF", &still), QStringLiteral("ready"));
        QVERIFY(!still.moves());
        // More frames than are kept
        Picture tooLong;
        QCOMPARE(stateOf(write("l.gif", gifOf(10, 10, 500)), "GIF", &tooLong), QStringLiteral("ready"));
        QVERIFY(tooLong.cut());
        QVERIFY(!tooLong.moves());
        QCOMPARE(stateOf(write("w.gif", gifOf(40, 30, 5).replace(6, 4, "\xb8\x0b\xb8\x0b")), "GIF"), QStringLiteral("large"));
    }

    void brokenPictures_data()
    {
        QTest::addColumn<QString>("format");
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<QString>("state");
        QTest::newRow("no data") << "PNG" << pngOf(10, 10) << "broken";
        QTest::newRow("bomb") << "PNG" << pngOf(30000, 30000) << "large";
        QTest::newRow("long") << "PNG" << pngOf(100000, 1) << "large";
        QTest::newRow("huge") << "PNG" << pngOf(0x7fffffff, 0x7fffffff) << "any";
        QTest::newRow("garbage") << "PNG" << QByteArray("\x89PNG\r\n\x1a\n") + QByteArray(1000, 'x') << "broken";
        QTest::newRow("jpeg") << "JPEG" << QByteArray("\xff\xd8\xff") + QByteArray(1000, 'x') << "broken";
        QTest::newRow("webp") << "WEBP" << QByteArray("RIFF\xff\xff\xff\x7fWEBPVP8 ") << "broken";
        QTest::newRow("gif") << "GIF" << QByteArray("GIF89a") << "broken";
        QTest::newRow("other format") << "TIFF" << QByteArray("II*") << "decoder";
        QTest::newRow("svg") << "SVG" << QByteArray("<svg") << "broken";
        QTest::newRow("large svg") << "SVG" << "<svg>" + QByteArray(3 << 20, ' ') + "</svg>" << "large";
        QByteArray laughs = "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' width='9' height='9'>"
                            "<g id='a0'><rect width='1' height='1'/></g>";
        for (int i = 1; i < 30; ++i) {
            laughs += "<g id='a" + QByteArray::number(i) + "'>";
            for (int k = 0; k < 10; ++k)
                laughs += "<use xlink:href='#a" + QByteArray::number(i - 1) + "'/>";
            laughs += "</g>";
        }
        QTest::newRow("uses of uses") << "SVG" << laughs + "</svg>" << "any";
        QTest::newRow("deep") << "SVG" << "<svg xmlns='http://www.w3.org/2000/svg' width='9' height='9'>"
                + QByteArray("<g>").repeated(200000) + QByteArray("</g>").repeated(200000) + "</svg>" << "any";
        QTest::newRow("uses itself") << "SVG"
                                     << QByteArray("<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink'>"
                                                   "<g id='a'><use xlink:href='#a'/></g></svg>")
                                     << "any";
    }

    void brokenPictures()
    {
        QFETCH(QString, format);
        QFETCH(QByteArray, data);
        QFETCH(QString, state);
        const QString got = stateOf(write("broken", data), format);
        QVERIFY(got != "reading");
        if (state != "any")
            QCOMPARE(got, state);
        qInfo("%s", qPrintable(got));
    }

    // QtSvg would open what a picture names.
    void svgsOpenNothing()
    {
        const QByteArray pipe = path("svg-pipe");
        QCOMPARE(mkfifo(pipe.constData(), 0600), 0);
        const QByteArray start = "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' width='9' height='9'>";
        for (const QByteArray &svg : {start + "<image xlink:href='" + pipe + "' width='9' height='9'/></svg>",
                                      start + "<image href=' file://" + pipe + "' width='9' height='9'/></svg>",
                                      start + "<g><IMAGE XLINK:HREF='" + pipe + "'/></g></svg>",
                                      start + "<image xlink:href='data:image/svg+xml;base64,PHN2Zy8+'/></svg>",
                                      "<?xml-stylesheet type='text/css' href='" + pipe + "'?>" + start + "</svg>",
                                      "<!DOCTYPE svg [<!ENTITY x '" + pipe + "'>]>" + start + "<image xlink:href='&x;'/></svg>"}) {
            QCOMPARE(svg + ' ' + stateOf(write("refers.svg", svg), "SVG").toUtf8(), svg + " refers");
            // Nobody reads the pipe.
            QCOMPARE(open(pipe.constData(), O_WRONLY | O_NONBLOCK | O_CLOEXEC), -1);
        }
        QCOMPARE(stateOf(write("inner.svg", start + "<defs><rect id='r' width='4' height='4'/></defs><use xlink:href='#r'/>"
                                                    "<a xlink:href='http://example.org/'><rect width='1' height='1'/></a></svg>"), "SVG"),
                 QStringLiteral("ready"));
    }

    void damagedPictures()
    {
        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QPainter(&image).drawEllipse(5, 5, 40, 30);
        QRandomGenerator random(7);
        for (const char *format : {"png", "jpeg", "webp", "gif"}) {
            const QByteArray file = path(QByteArray("good.") + format);
            if (qstrcmp(format, "gif") == 0)
                write(QByteArray("good.gif"), gifOf(20, 20, 3));
            else
                QVERIFY(image.save(QString::fromUtf8(file), format));
            QFile f(QString::fromUtf8(file));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray good = f.readAll();
            for (int i = 0; i < 12; ++i) {
                QByteArray bad = good;
                for (int k = 0; k < 6; ++k)
                    bad[random.bounded(int(bad.size()))] = char(random.bounded(256));
                if (i % 3 == 0)
                    bad.truncate(random.bounded(int(bad.size())));
                const QString state = stateOf(write("bad", bad), QString::fromLatin1(format).toUpper());
                QVERIFY2(state != "reading", format);
            }
        }
    }

    void decoderMisbehaves_data()
    {
        QTest::addColumn<QByteArray>("script");
        QTest::addColumn<QString>("state");
        QTest::newRow("dies") << QByteArray("kill -9 $$") << "broken";
        QTest::newRow("silent") << QByteArray("exit 0") << "broken";
        QTest::newRow("garbage") << QByteArray("head -c 100000 /dev/zero") << "broken";
        QTest::newRow("frame of 4 GiB") << QByteArray("printf 'AFP1\\1\\0\\0\\0\\1\\0\\0\\0\\377\\377\\377\\377\\1\\0\\0\\0\\0\\0\\0\\0'; sleep 1") << "broken";
        QTest::newRow("endless frames") << QByteArray("printf 'AFP1\\1\\0\\0\\0\\1\\0\\0\\0'; while :; do printf '\\1\\0\\0\\0\\1\\0\\0\\0\\144\\0\\0\\0abcd'; done") << "broken";
        QTest::newRow("header only") << QByteArray("printf 'AFP1\\1\\0\\0\\0\\1\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0'") << "broken";
    }

    void decoderMisbehaves()
    {
        QFETCH(QByteArray, script);
        QFETCH(QString, state);
        const QByteArray program = write("decoder.sh", "#!/bin/sh\n" + script + "\n");
        chmod(program.constData(), 0755);
        Picture::setDecoder(QString::fromUtf8(program));
        QCOMPARE(stateOf(write("any.png", "x"), "PNG"), state);
    }

    void decoderHangs()
    {
        const QByteArray program = write("hang.sh", "#!/bin/sh\nexec sleep 1000\n");
        chmod(program.constData(), 0755);
        Picture::setDecoder(QString::fromUtf8(program));
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(stateOf(write("any.png", "x"), "PNG"), QStringLiteral("slow"));
        QVERIFY(timer.elapsed() < Picture::Patience + 2000);
        Picture::setDecoder(QStringLiteral("/not/there"));
        QCOMPARE(stateOf(path("any.png"), "PNG"), QStringLiteral("decoder"));
        Picture::setDecoder(QStringLiteral(DECODER));
        QCOMPARE(stateOf(path("pipe"), "PNG"), QStringLiteral("special"));
        QCOMPARE(stateOf(path("gone.png"), "PNG"), QStringLiteral("gone"));
        // Closed while it decodes
        for (int i = 0; i < 10; ++i) {
            Picture picture;
            stateOf(path("p.png"), "PNG", &picture, i * 5);
        }
    }

    // Changes

    QByteArray tree(const QByteArray &name)
    {
        const QByteArray p = path(name);
        mkdir(p.constData(), 0755);
        mkdir((p + "/sub").constData(), 0755);
        mkdir((p + "/sub/empty").constData(), 0755);
        write(name + "/one", "1");
        write(name + "/sub/two\xff", "22");
        symlink("/etc", (p + "/to-etc").constData());
        symlink("..", (p + "/sub/up").constData());
        return p;
    }

    bool exists(const QByteArray &p) const
    {
        struct stat st;
        return lstat(p.constData(), &st) == 0;
    }

    QByteArray content(const QByteArray &p) const
    {
        const Path::Fd fd(open(p.constData(), O_RDONLY | O_CLOEXEC));
        QByteArray out(100, 0);
        const ssize_t n = fd.valid() ? ::read(fd.get(), out.data(), 100) : -1;
        return n < 0 ? QByteArray("?") : out.left(n);
    }

    void onlyInPlaces()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        const QByteArray home = m_dir.path().toUtf8();
        const QByteArray file = write("mine", "x");
        QVERIFY(Changes::mayChange(file));
        QVERIFY(Changes::mayAdd(home));
        for (const char *p : {"/", "/etc", "/etc/passwd", "/usr/bin", "/proc/self/status", "/dev/null", "/tmp", "/home", "/var/tmp/x",
                              "/tmp/..", "/tmp/.", "/tmp/"})
            QVERIFY2(!Changes::mayChange(p), p);
        QVERIFY(!Changes::mayChange(home));
        QVERIFY(!Changes::mayAdd("/etc"));
        QVERIFY(!Changes::mayAdd("/usr/share"));
        // By a link into somewhere else
        symlink("/etc", (home + "/system").constData());
        QVERIFY(!Changes::mayChange(home + "/system/passwd"));
        QVERIFY(Changes::mayChange(home + "/system")); // the link itself
        Changes::Progress progress;
        QCOMPARE(Changes::look(home + "/system/passwd", &progress).problem, QStringLiteral("place"));
        QCOMPARE(Changes::rename(home + "/system/passwd", "x"), QStringLiteral("place"));
        QCOMPARE(Changes::makeFolder(home + "/system", "x"), QStringLiteral("place"));
        QByteArray made;
        QCOMPARE(Changes::copy(file, home + "/system", &progress, &made), QStringLiteral("place"));
        QCOMPARE(Changes::move(home + "/system/passwd", home, &progress, &made), QStringLiteral("place"));
    }

    void removes()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        Changes::Progress progress;
        const QByteArray t = tree("tree");
        Changes::Subject subject = Changes::look(t, &progress);
        QCOMPARE(subject.problem, QString());
        QCOMPARE(subject.files, 4); // two files, two links
        QCOMPARE(subject.folders, 2);
        QCOMPARE(subject.bytes, qint64(3));
        // More than was asked about: nothing goes.
        write("tree/sub/more", "x");
        QCOMPARE(Changes::remove(t, subject, &progress), QStringLiteral("changed"));
        QVERIFY(exists(t + "/one"));
        subject = Changes::look(t, &progress);
        QCOMPARE(Changes::remove(t, subject, &progress), QString());
        QVERIFY(!exists(t));
        QVERIFY(exists("/etc/passwd"));

        // Another file in the place of one that was counted
        const QByteArray swapped = tree("swapped");
        subject = Changes::look(swapped, &progress);
        QCOMPARE(::rename((swapped + "/one").constData(), path("one-kept").constData()), 0);
        write("swapped/one", "new");
        QCOMPARE(Changes::remove(swapped, subject, &progress), QStringLiteral("changed"));
        QCOMPARE(content(swapped + "/one"), QByteArray("new"));

        // Only the link
        const QByteArray target = tree("target");
        const QByteArray link = path("link-to-target");
        symlink("target", link.constData());
        subject = Changes::look(link, &progress);
        QVERIFY(subject.link && !subject.folder);
        QCOMPARE(subject.files, 1);
        QCOMPARE(Changes::remove(link, subject, &progress), QString());
        QVERIFY(!exists(link));
        QVERIFY(exists(target + "/one"));

        // Something else by now
        const QByteArray file = write("other", "1");
        subject = Changes::look(file, &progress);
        rename(file.constData(), (file + ".kept").constData());
        write("other", "2");
        QCOMPARE(Changes::remove(file, subject, &progress), QStringLiteral("changed"));
        QCOMPARE(content(file), QByteArray("2"));
        unlink(file.constData());
        mkdir(file.constData(), 0755);
        QCOMPARE(Changes::remove(file, subject, &progress), QStringLiteral("changed"));
        subject = Changes::look(target, &progress);
        Changes::Progress cancelled;
        cancelled.cancel = true;
        QCOMPARE(Changes::remove(target, subject, &cancelled), QStringLiteral("cancelled"));
        QVERIFY(exists(target + "/one"));

        // Deeper than is gone into
        QByteArray deep = path("deep");
        const QByteArray top = deep;
        for (int i = 0; i < 80; ++i) {
            mkdir(deep.constData(), 0755);
            deep += "/d";
        }
        QCOMPARE(Changes::look(top, &progress).problem, QStringLiteral("deep"));
        if (geteuid() != 0) {
            const QByteArray locked = tree("locked");
            chmod((locked + "/sub").constData(), 0500);
            subject = Changes::look(locked, &progress);
            QCOMPARE(Changes::remove(locked, subject, &progress), QStringLiteral("denied"));
            chmod((locked + "/sub").constData(), 0700);
        }
    }

    void renames()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        const QByteArray a = write("ra", "a"), b = write("rb", "b");
        QCOMPARE(Changes::rename(a, "rb"), QStringLiteral("exists"));
        QCOMPARE(content(b), QByteArray("b"));
        for (const QByteArray &bad : {QByteArray(""), QByteArray("."), QByteArray(".."), QByteArray("x/y"), QByteArray("x\ny"),
                                      QByteArray(256, 'x')})
            QCOMPARE(Changes::rename(a, bad), QStringLiteral("name"));
        QCOMPARE(Changes::rename(a, "ż 1"), QString());
        QCOMPARE(content(path("ż 1")), QByteArray("a"));
        QCOMPARE(Changes::rename(a, "x"), QStringLiteral("gone"));
        QCOMPARE(Changes::makeFolder(m_dir.path().toUtf8(), "rb"), QStringLiteral("exists"));
        QCOMPARE(Changes::makeFolder(m_dir.path().toUtf8(), "made"), QString());
        QVERIFY(exists(path("made")));
    }

    void copies()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        Changes::Progress progress;
        QByteArray made;
        const QByteArray t = tree("source"), into = path("into");
        mkdir(into.constData(), 0755);
        QCOMPARE(Changes::copy(t, into, &progress, &made), QString());
        QCOMPARE(made, into + "/source");
        QCOMPARE(content(into + "/source/sub/two\xff"), QByteArray("22"));
        char link[100] = {};
        QCOMPARE(readlink((into + "/source/to-etc").constData(), link, 99), ssize_t(4));
        QCOMPARE(QByteArray(link), QByteArray("/etc"));
        QCOMPARE(Changes::copy(t, into, &progress, &made), QString());
        QCOMPARE(made, into + "/source (2)");
        const QByteArray file = write("a.tar", "data");
        QCOMPARE(Changes::copy(file, m_dir.path().toUtf8(), &progress, &made), QString());
        QCOMPARE(made, path("a (2).tar"));
        QCOMPARE(Changes::copy(t, t + "/sub", &progress, &made), QStringLiteral("inside"));
        QCOMPARE(Changes::move(t, t, &progress, &made), QStringLiteral("inside"));
        QCOMPARE(Changes::copy("/proc", into, &progress, &made), QStringLiteral("place"));
        QCOMPARE(Changes::copy("/sys", into, &progress, &made), QStringLiteral("place"));
        QCOMPARE(Changes::copy("/dev/mqueue", into, &progress, &made), QStringLiteral("place"));
        QCOMPARE(Changes::copy("/proc/version", into, &progress, &made), QStringLiteral("place"));
        mkfifo((t + "/pipe").constData(), 0600);
        QCOMPARE(Changes::copy(t, into, &progress, &made), QStringLiteral("special"));
        QVERIFY(!exists(into + "/source (3)"));
        Changes::Progress cancelled;
        cancelled.cancel = true;
        QCOMPARE(Changes::copy(file, into, &cancelled, &made), QStringLiteral("cancelled"));
        QVERIFY(!exists(into + "/a.tar"));
        // Nothing unfinished stays.
        const Listing left = list(into, nullptr, nullptr);
        for (const Entry &e : left.entries)
            QVERIFY2(!e.name.endsWith(".part"), e.name);
        // From a system path, but not back
        QCOMPARE(Changes::copy("/etc/hostname", into, &progress, &made), QString());
    }

    void moves()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        Changes::Progress progress;
        QByteArray made;
        const QByteArray t = tree("moved"), into = path("into2");
        mkdir(into.constData(), 0755);
        write("into2/moved", "in the way");
        QCOMPARE(Changes::move(t, into, &progress, &made), QString());
        QCOMPARE(made, into + "/moved (2)");
        QVERIFY(!exists(t));
        QCOMPARE(content(into + "/moved"), QByteArray("in the way"));
        QCOMPARE(Changes::move(made, into, &progress, &made), QString());
        QVERIFY(exists(into + "/moved (2)/one"));
    }

    // What changes while it is moved to another file system stays.
    void movesWhileItChanges()
    {
        const QByteArray disk = qgetenv("TEST_LARGE_DISK");
        if (disk.isEmpty())
            QSKIP("no TEST_LARGE_DISK");
        qputenv("HOME", m_dir.path().toUtf8());
        for (int mode = 0; mode < 3; ++mode) {
            const QByteArray folder = path("busy" + QByteArray::number(mode));
            mkdir(folder.constData(), 0755);
            for (int i = 0; i < 40; ++i)
                write("busy" + QByteArray::number(mode) + "/f" + QByteArray::number(i), QByteArray(4 << 20, 'x'));
            Changes::Progress progress;
            std::atomic<bool> over(false);
            std::thread other([&] {
                while (progress.done < 20 && !over)
                    usleep(100);
                if (mode == 0) {
                    const int fd = open((folder + "/f0").constData(), O_WRONLY | O_APPEND | O_CLOEXEC);
                    QCOMPARE(::write(fd, "PRECIOUS", 8), ssize_t(8));
                    close(fd);
                } else if (mode == 1) {
                    rename((folder + "/f0").constData(), (folder + "/../kept").constData());
                    const int fd = open((folder + "/new-note").constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
                    close(fd);
                } else {
                    const int fd = open((folder + "/f0").constData(), O_WRONLY | O_CLOEXEC);
                    QCOMPARE(::write(fd, "y", 1), ssize_t(1));
                    close(fd);
                }
            });
            QByteArray made;
            const Changes::Result result = Changes::move(folder, disk, &progress, &made);
            over = true;
            other.join();
            QCOMPARE(result, QStringLiteral("changed"));
            QVERIFY(exists(folder + (mode == 1 ? "/new-note" : "/f0")));
            QVERIFY(exists(folder + "/f39"));
        }
    }

    // To a small file system of its own: set by what runs the tests
    void fullDisk()
    {
        const QByteArray disk = qgetenv("TEST_SMALL_DISK");
        if (disk.isEmpty())
            QSKIP("no TEST_SMALL_DISK");
        qputenv("HOME", m_dir.path().toUtf8());
        Changes::Progress progress;
        QByteArray made;
        const QByteArray large = write("large", QByteArray(3 << 20, 'x'));
        QCOMPARE(Changes::copy(large, disk, &progress, &made), QStringLiteral("full"));
        QVERIFY(!exists(disk + "/large"));
        // All of it, then nothing is left behind
        const QByteArray folder = tree("moved2");
        QCOMPARE(Changes::move(folder, disk, &progress, &made), QString());
        QVERIFY(!exists(folder));
        QCOMPARE(content(disk + "/moved2/sub/two\xff"), QByteArray("22"));
        // Back again
        QCOMPARE(Changes::move(disk + "/moved2", m_dir.path().toUtf8(), &progress, &made), QString());
        QVERIFY(!exists(disk + "/moved2"));
        // Many small ones, each of which takes a block
        const QByteArray many = path("manysmall");
        mkdir(many.constData(), 0755);
        for (int i = 0; i < 400; ++i)
            write("manysmall/" + QByteArray::number(i), "x");
        QCOMPARE(Changes::move(many, disk, &progress, &made), QStringLiteral("full"));
        QVERIFY(exists(many + "/399"));
        QVERIFY(!exists(disk + "/manysmall"));
        // A file system in a folder is left alone.
        QCOMPARE(Changes::look(disk, &progress).problem, QStringLiteral("place"));
    }

    void actionsAskFirst()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        Actions actions;
        QSignalSpy counted(&actions, &Actions::counted), finished(&actions, &Actions::finished), checked(&actions, &Actions::checked);
        const QString file = Path::handle(write("asked", "x"));
        QVERIFY(!actions.remove(file)); // not counted
        actions.count(file);
        QTRY_COMPARE(counted.size(), 1);
        QCOMPARE(counted[0][1].toString(), QString());
        QVERIFY(!actions.remove(Path::handle(path("mine"))));
        QVERIFY(actions.remove(file));
        QVERIFY(actions.busy());
        QVERIFY(!actions.makeFolder(Path::handle(m_dir.path().toUtf8()), "two")); // one at a time
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished[0][0].toString(), QString());
        QVERIFY(!actions.remove(file));
        actions.check("/etc/passwd");
        QTRY_COMPARE(checked.size(), 1);
        QVERIFY(!checked[0][1].toBool());

        const QString other = Path::handle(write("held", "x"));
        actions.hold(other, true);
        QCOMPARE(actions.heldName(), QStringLiteral("held"));
        QVERIFY(actions.put(Path::handle(path("made"))));
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(finished[1][1].toString(), Path::handle(path("made/held")));
        QCOMPARE(actions.held(), QString());
        QCOMPARE(actions.editable(Path::handle("/a/ż.txt")), QStringLiteral("ż.txt"));
        QCOMPARE(actions.editable(Path::handle("/a/\xff.txt")), QString());
    }

    // A file system that does not answer
    void threadsThatHang()
    {
        QObject owner;
        std::atomic<bool> go(false);
        int started = 0;
        while (Jobs::run(&owner, [&go]() -> Jobs::Done {
            while (!go)
                usleep(1000);
            return {};
        }))
            QVERIFY(++started < 100);
        Directory directory;
        directory.setPath("/");
        QCOMPARE(directory.state(), QStringLiteral("busy"));
        TextModel text;
        text.setHandle("/etc/passwd");
        QCOMPARE(text.state(), QStringLiteral("busy"));
        go = true;
        QTRY_COMPARE(Jobs::running(), 0);
        directory.refresh();
        QTRY_COMPARE(directory.state(), QStringLiteral("ready"));
    }

    void places()
    {
        qputenv("HOME", m_dir.path().toUtf8());
        Places places;
        QTRY_VERIFY(places.ready());
        QVERIFY(places.rowCount() >= 3);
        QCOMPARE(places.data(places.index(0), Qt::UserRole + 1).toString(), QStringLiteral("home"));
        QVERIFY(!places.data(places.index(0), Qt::UserRole + 4).toString().isEmpty());
    }

    void zLeaves()
    {
        QObject owner;
        static std::atomic<bool> go(false);
        QVERIFY(Jobs::run(&owner, []() -> Jobs::Done {
            while (!go)
                usleep(1000);
            return {};
        }));
        QElapsedTimer timer;
        timer.start();
        QVERIFY(!Jobs::shutdown());
        QVERIFY(timer.elapsed() < 2500);
        go = true;
        QVERIFY(Jobs::shutdown());
        QVERIFY(!Jobs::run(&owner, []() -> Jobs::Done { return {}; }));
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    TestFiles test;
    return QTest::qExec(&test, argc, argv);
}

#include "test-files.moc"
