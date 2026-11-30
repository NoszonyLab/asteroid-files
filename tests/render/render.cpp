// SPDX-License-Identifier: GPL-3.0-or-later
// render <qm file> <size> <round or square> <output directory>
// Walks through the pages and draws them. Fails if QML complains or a text is outside the screen.
#include "filedetails.h"
#include "jobs.h"
#include "picture.h"
#include "types.h"

#include <QAbstractItemModel>
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QQuickItem>
#include <QQuickView>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>
#include <QWheelEvent>
#include <QtMath>

#include <cmath>
#include <sys/stat.h>
#include <unistd.h>

static int problems = 0;

static void message(QtMsgType type, const QMessageLogContext &, const QString &text)
{
    // The gestures of the watch need Wayland; the other is Qt's own keyboard.
    if (text.contains("wl_display") || text.contains("PopupList"))
        return;
    fprintf(stderr, "%s\n", qPrintable(text));
    if (type != QtDebugMsg && type != QtInfoMsg)
        ++problems;
}

static QByteArray s_base;

static void write(const QByteArray &name, const QByteArray &data)
{
    QFile file(QFile::decodeName(s_base + '/' + name));
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
        qFatal("cannot write %s", name.constData());
}

static void fill()
{
    const QDir dir(QString::fromUtf8(s_base));
    for (const char *sub : {"Downloads", "Pictures", "Music", "Empty", "Watchfaces 2026"})
        dir.mkdir(QString::fromLatin1(sub));
    write("notes.md", "# Notes\n\nBuy bread, milk and a new strap for the watch.\n\n"
                      "Zażółć gęślą jaźń.\n\n\tIndented\nשלום עולם\n"
                          + QByteArray("A longer line that has to be wrapped a few times on a screen this small. ").repeated(3) + "\n\n"
                          + QByteArray("Row after row\n").repeated(300));
    write("asteroid-files_0.1.0.ipk", "!<arch>\n");
    write("song.mp3", "ID3" + QByteArray(5000, 'x'));
    write("database.db", QByteArray("SQLite format 3\0", 16) + QByteArray("\x10\x00\x02\x02\x00\x40\x20\x20\x00\x00\x00\x0c", 12).repeated(10));
    write("a very long name of a file that nobody can read on a watch.txt", "x");
    write("line\nbreak and \xff.txt", "x");
    write("\u202Egpj.evil.exe", "x");
    write(".profile", "x");
    write("empty.txt", "");
    if (symlink("nowhere", (s_base + "/broken link").constData()) != 0 || symlink("notes.md", (s_base + "/link to notes").constData()) != 0
        || mkfifo((s_base + "/pipe").constData(), 0600) != 0)
        qFatal("no links");
    QImage picture(1200, 800, QImage::Format_RGB32);
    QPainter p(&picture);
    QLinearGradient sky(0, 0, 0, 800);
    sky.setColorAt(0, "#1b3a6b");
    sky.setColorAt(0.6, "#e8a15b");
    sky.setColorAt(1, "#3a1f2b");
    p.fillRect(picture.rect(), sky);
    p.setBrush(QColor("#ffe9b0"));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPoint(620, 430), 90, 90);
    p.setBrush(QColor("#20303a"));
    p.drawPolygon(QPolygon({{0, 800}, {0, 560}, {250, 380}, {480, 610}, {760, 450}, {1200, 640}, {1200, 800}}));
    p.end();
    picture.save(QString::fromUtf8(s_base + "/Pictures/sunset.png"));
    write("Pictures/broken.png", "\x89PNG\r\n\x1a\n garbage");
}

// Whether what is drawn of a text is on the screen
static void check(QQuickItem *item, int size, bool round, const QString &where)
{
    if (!item->isVisible() || item->opacity() == 0)
        return;
    const QString text = item->property("text").toString();
    if (item->inherits("QQuickText") && !text.trimmed().isEmpty()) {
        const double width = qMin(item->width(), item->property("contentWidth").toDouble());
        const double height = qMin(item->height(), item->property("contentHeight").toDouble());
        const int alignment = item->property("effectiveHorizontalAlignment").toInt();
        const double x = alignment == Qt::AlignRight ? item->width() - width
            : alignment == Qt::AlignHCenter          ? (item->width() - width) / 2
                                                     : 0;
        const QRectF r = item->mapRectToScene(QRectF(x, height * 0.2, width, height * 0.6));
        // What scrolls may be half outside; what is in the middle may not be.
        if (r.top() > size * 0.16 && r.bottom() < size * 0.84) {
            for (const QPointF &point : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()}) {
                const QPointF d = point - QPointF(size / 2.0, size / 2.0);
                const bool in = round ? std::hypot(d.x(), d.y()) <= size / 2.0
                                      : qAbs(d.x()) <= size / 2.0 && qAbs(d.y()) <= size / 2.0;
                if (!in) {
                    qWarning("%s: \"%s\" is outside", qPrintable(where), qPrintable(text.left(60)));
                    break;
                }
            }
        }
        if (item->property("truncated").toBool())
            qInfo("%s: \"%s\" is cut", qPrintable(where), qPrintable(text.left(60)));
    }
    for (auto *child : item->childItems())
        check(child, size, round, where);
}

class Walk
{
public:
    Walk(QQuickView *view, int size, bool round, QString out, QString language)
        : m_view(view), m_size(size), m_round(round), m_out(std::move(out)), m_language(std::move(language)) {}

    QObject *app() const { return m_view->rootObject(); }
    QQuickItem *front() const { return app()->property("frontPage").value<QQuickItem *>(); }

    QString handle(const QByteArray &name) const { return Path::handle(name.isEmpty() ? s_base : s_base + '/' + name); }

    void open(const QByteArray &name, bool folder)
    {
        QMetaObject::invokeMethod(app(), "open", Q_ARG(QVariant, handle(name)), Q_ARG(QVariant, folder));
        QTest::qWait(900);
    }

    void details(const QByteArray &name)
    {
        QMetaObject::invokeMethod(app(), "openDetails", Q_ARG(QVariant, handle(name)));
        QTest::qWait(900);
    }

    void back()
    {
        auto *stack = app()->findChild<QQuickItem *>("stack");
        QMetaObject::invokeMethod(stack, "pop", Q_ARG(QVariant, QVariant::fromValue(front())));
        QTest::qWait(300);
    }

    void turn(int detents, int wait = 160, int after = 450)
    {
        for (int i = 0; i < qAbs(detents); ++i) {
            const QPointF middle(m_size / 2.0, m_size / 2.0);
            QWheelEvent event(middle, m_view->mapToGlobal(middle), QPoint(), QPoint(0, detents > 0 ? -120 : 120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(m_view, &event);
            QTest::qWait(wait);
        }
        QTest::qWait(after);
    }

    void tap(double x, double y)
    {
        QTest::mouseClick(m_view, Qt::LeftButton, Qt::NoModifier, QPoint(int(x * m_size), int(y * m_size)));
        QTest::qWait(150);
    }

    void click(double x, double y)
    {
        QTest::mouseClick(m_view, Qt::LeftButton, Qt::NoModifier, QPoint(int(x * m_size), int(y * m_size)));
        QTest::qWait(700);
    }

    void swipe(QPointF from, QPointF to, int after = 500)
    {
        const QPoint a = (from * m_size).toPoint(), b = (to * m_size).toPoint();
        QTest::mousePress(m_view, Qt::LeftButton, Qt::NoModifier, a);
        for (int i = 1; i <= 10; ++i) {
            QTest::mouseMove(m_view, a + (b - a) * i / 10);
            QTest::qWait(16);
        }
        QTest::mouseRelease(m_view, Qt::LeftButton, Qt::NoModifier, b);
        QTest::qWait(after);
    }

    // Without a window manager, the app is not the active one and does not look itself.
    void refresh()
    {
        QMetaObject::invokeMethod(front(), "refresh");
        QTest::qWait(600);
    }

    // Of the list in front
    QQuickItem *rows() const
    {
        return front()->objectName() == "rows" ? front() : front()->findChild<QQuickItem *>("rows");
    }

    double at() const { return rows()->property("contentY").toDouble() / m_size; }

    int count() const { return rows()->property("count").toInt(); }

    // Where the middle of a row is on the screen, 0 to 1
    double middle(int row) const
    {
        const double height = rows()->property("rowHeight").toDouble() / m_size;
        return (row + 0.5) * height - at();
    }

    // Taps the row where it is, which need not be the middle; scrolls only if it is not to be seen.
    void clickRow(int row)
    {
        for (int i = 0; i < 100 && middle(row) > 0.8; ++i)
            turn(1);
        click(0.5, middle(row));
    }

    void expect(bool ok, const char *what)
    {
        if (!ok)
            qWarning("wrong: %s", what);
    }

    void shot(const QString &name)
    {
        const QString where = QStringList{name, m_language, (m_round ? "round" : "square") + QString::number(m_size)}.join('-');
        check(front(), m_size, m_round, where);
        QImage image = m_view->grabWindow();
        if (m_round) {
            QImage cut(image.size(), QImage::Format_ARGB32_Premultiplied);
            cut.fill(Qt::transparent);
            QPainter painter(&cut);
            painter.setRenderHint(QPainter::Antialiasing);
            QPainterPath path;
            path.addEllipse(cut.rect());
            painter.setClipPath(path);
            painter.drawImage(0, 0, image);
            painter.end();
            image = cut;
        }
        if (!image.save(m_out + '/' + where + ".png"))
            qFatal("cannot save");
    }

private:
    QQuickView *m_view;
    int m_size;
    bool m_round;
    QString m_out;
    QString m_language;
};

int main(int argc, char **argv)
{
    qInstallMessageHandler(message);
    QTemporaryDir home;
    s_base = home.path().toUtf8() + "/ceres";
    QDir().mkdir(QString::fromUtf8(s_base));
    qputenv("HOME", s_base);
    qputenv("XDG_CONFIG_HOME", home.path().toUtf8() + "/config");
    QGuiApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() != 5)
        return 2;
    app.setFont(QFont("Noto Sans"));
    QTranslator translator;
    if (!translator.load(args[1]))
        return 2;
    app.installTranslator(&translator);
    const QString language = QFileInfo(args[1]).completeSuffix().section('.', 0, 0);
    QLocale::setDefault(QLocale(language));
    const int size = args[2].toInt();
    fill();
    Picture::setDecoder(QStringLiteral(DECODER));
    registerTypes();

    QQuickView view;
    view.setColor(Qt::black);
    view.setSource(QUrl("qrc:/Files/main.qml"));
    view.resize(size, size);
    view.show();
    if (view.status() != QQuickView::Ready || !QTest::qWaitForWindowExposed(&view))
        return 1;
    Walk walk(&view, size, args[3] == "round", args[4], language);
    QTest::qWait(600);

    walk.shot("01-places");
    // A tap opens the row that is tapped, wherever it is.
    walk.expect(qAbs(walk.middle(1) - 0.5) > 0.08, "the second place is not in the middle");
    walk.click(0.5, walk.middle(1));
    walk.expect(walk.front()->property("handle").toString() == walk.handle("Downloads"), "a tap opens the place that is tapped");
    walk.back();
    walk.turn(3);
    walk.shot("02-places-turned");
    walk.turn(-3);
    walk.click(0.5, walk.middle(0)); // home
    walk.expect(walk.front()->property("handle").toString() == walk.handle(""), "a tap opens the place");
    walk.shot("03-folder");

    // Every detent the same, and no row is moved to anywhere
    const double start = walk.at();
    walk.turn(1);
    const double detent = walk.at() - start;
    walk.expect(qAbs(detent - 0.075) < 0.004, "a detent is less than half a row");
    walk.turn(4);
    walk.expect(qAbs(walk.at() - start - 5 * detent) < 0.01, "five detents are five times as far");
    walk.shot("04-folder-turned");
    walk.turn(-5);
    walk.expect(qAbs(walk.at() - start) < 0.005, "and back");
    walk.turn(5, 25);
    walk.expect(walk.at() - start > 7 * detent, "turned quickly it goes further");
    walk.turn(-30, 25);
    walk.expect(qAbs(walk.at() - start) < 0.005, "the start is the end");
    // A finger stops it, and opens nothing by that.
    walk.turn(6, 10, 0);
    walk.tap(0.5, 0.5);
    const double stopped = walk.at();
    QTest::qWait(400);
    walk.expect(stopped > start && qAbs(walk.at() - stopped) < 0.002, "a finger stops it");
    walk.expect(walk.front()->property("handle").toString() == walk.handle(""), "and opens nothing");
    walk.turn(-30, 25);
    // It goes on after a swipe, and ends where it ends.
    walk.swipe({0.5, 0.8}, {0.5, 0.6}, 0);
    const double released = walk.at();
    QTest::qWait(1500);
    walk.expect(walk.at() - released > 0.05, "it goes on after a swipe");
    walk.turn(-40, 25);

    // The last row comes up to where one can read it, and a tap opens it.
    walk.turn(60, 25);
    const int last = walk.count() - 1;
    walk.expect(walk.middle(last) > 0.3 && walk.middle(last) < 0.7, "the last row is reachable");
    walk.shot("05-folder-end");
    auto *model = walk.rows()->property("model").value<QAbstractItemModel *>();
    const auto handleOf = [model](int row) { return model->data(model->index(row, 0), model->roleNames().key("handle")).toString(); };
    const QString lastHandle = handleOf(last);
    walk.click(0.5, walk.middle(last));
    walk.expect(walk.front()->property("handle").toString() == lastHandle, "a tap opens the last row");
    walk.back();
    // Something new above moves nothing that is seen.
    walk.turn(-4);
    const double place = walk.middle(last);
    write("0 new", "x");
    walk.refresh();
    walk.expect(handleOf(last + 1) == lastHandle && qAbs(walk.middle(last + 1) - place) < 0.005, "the rows stay where they are");
    walk.turn(-60, 25);
    write("00 new", "x");
    walk.refresh();
    walk.expect(qAbs(walk.at() - start) < 0.005, "what is new at the start is seen there");
    walk.back();

    // The same far down in a long folder, also at its end
    for (int i = 10000; i < 10300; ++i)
        write("Music/m" + QByteArray::number(i), "x");
    walk.open("Music", true);
    for (int turns : {120, 400}) {
        walk.turn(turns, 8);
        const int row = turns == 120 ? 60 : walk.count() - 1;
        walk.rows()->setProperty("contentY", turns == 120 ? walk.rows()->property("rowHeight").toDouble() * 58 : walk.at() * size);
        QTest::qWait(200);
        const double there = walk.middle(row);
        write("Music/a" + QByteArray::number(turns), "x");
        walk.refresh();
        // Where it really is, not where it is reckoned to be
        QQuickItem *seen = nullptr;
        QMetaObject::invokeMethod(walk.rows(), "itemAtIndex", Q_RETURN_ARG(QQuickItem *, seen), Q_ARG(int, row + 1));
        const double now = seen ? seen->mapToScene(QPointF(0, seen->height() / 2)).y() / size : -1;
        walk.expect(qAbs(now - there) < 0.005, "the rows of a long folder stay where they are");
    }
    walk.back();
    walk.open("", true);
    QMetaObject::invokeMethod(walk.front(), "menu");
    QTest::qWait(700);
    walk.shot("06-menu");
    walk.back();
    walk.swipe({0.02, 0.5}, {0.9, 0.5});
    walk.expect(!walk.front()->property("handle").isValid(), "a swipe from the left goes back");

    walk.open("Empty", true);
    walk.shot("07-empty");
    walk.back();
    walk.open("not there", true);
    walk.shot("08-gone");
    walk.back();
    walk.open("notes.md", false);
    walk.shot("09-text");
    walk.swipe({0.5, 0.8}, {0.5, 0.3});
    QTest::qWait(800);
    walk.shot("10-text-scrolled");
    auto *lines = walk.front()->findChild<QQuickItem *>("lines");
    const double before = lines->property("contentY").toDouble();
    walk.turn(1);
    walk.expect(qAbs((lines->property("contentY").toDouble() - before) / size - detent) < 0.004, "a detent is as far in a text");
    QMetaObject::invokeMethod(lines->parentItem(), "zoomTo", Q_ARG(QVariant, 8.5));
    QTest::qWait(200);
    walk.shot("11-text-large");
    walk.back();
    walk.open("Pictures/sunset.png", false);
    QTest::qWait(1200);
    walk.shot("12-picture");
    walk.turn(6);
    walk.shot("13-picture-large");
    walk.swipe({0.6, 0.5}, {0.3, 0.6});
    walk.shot("14-picture-moved");
    walk.turn(-20, 30);
    walk.shot("15-picture-whole");
    walk.click(0.5, 0.5);
    walk.shot("16-picture-caption");
    walk.back();
    walk.open("Pictures/broken.png", false);
    QTest::qWait(1200);
    walk.shot("17-picture-broken");
    walk.back();
    walk.open("song.mp3", false);
    walk.shot("18-media");
    walk.back();
    walk.open("database.db", false);
    walk.shot("19-data");
    walk.turn(4);
    walk.shot("20-data-turned");
    walk.back();
    walk.details("link to notes");
    walk.shot("21-details");
    walk.back();
    walk.open("pipe", false);
    walk.shot("22-pipe");
    walk.back();
    const QByteArray package = qgetenv("RENDER_IPK");
    if (!package.isEmpty()) {
        QMetaObject::invokeMethod(walk.app(), "open", Q_ARG(QVariant, Path::handle(package)), Q_ARG(QVariant, false));
        QTest::qWait(900);
        walk.shot("23-package");
        walk.turn(3);
        walk.shot("24-package-turned");
        walk.back();
    }
    walk.open("", true);
    QMetaObject::invokeMethod(walk.app(), "openFileMenu", Q_ARG(QVariant, walk.handle("notes.md")), Q_ARG(QVariant, QStringLiteral("notes.md")));
    QTest::qWait(900);
    walk.shot("25-file-menu");
    walk.clickRow(4); // delete
    walk.shot("26-ask-file");
    walk.back();
    walk.back();
    const QString longName = QStringLiteral("Recording of the meeting with everybody on the first of november, second part.txt");
    QMetaObject::invokeMethod(walk.app(), "openAsk", Q_ARG(QVariant, walk.handle("notes.md")), Q_ARG(QVariant, longName));
    QTest::qWait(900);
    walk.shot("26b-ask-long");
    walk.back();
    const auto askFolder = [&walk] {
        QMetaObject::invokeMethod(walk.app(), "openFileMenu", Q_ARG(QVariant, walk.handle("Pictures")), Q_ARG(QVariant, QStringLiteral("Pictures")));
        QTest::qWait(900);
        walk.clickRow(4);
    };
    askFolder();
    walk.shot("27-ask-folder");
    walk.tap(0.635, 0.805);
    walk.expect(QFile::exists(QString::fromUtf8(s_base + "/Pictures")), "a folder is asked about twice");
    walk.tap(0.635, 0.805);
    walk.expect(QFile::exists(QString::fromUtf8(s_base + "/Pictures")), "a double tap is no answer");
    QTest::qWait(1100);
    walk.shot("28-ask-again");
    walk.click(0.635, 0.805);
    walk.expect(!QFile::exists(QString::fromUtf8(s_base + "/Pictures")), "the second answer deletes it");
    walk.expect(walk.front()->property("handle").toString() == walk.handle(""), "back in the folder");
    QMetaObject::invokeMethod(walk.app(), "openName", Q_ARG(QVariant, walk.handle("")), Q_ARG(QVariant, true));
    QTest::qWait(900);
    walk.shot("29-new-folder");
    walk.back();
    auto *work = walk.app()->findChild<QQuickItem *>("work");
    work->setProperty("problem", "full");
    QTest::qWait(400);
    walk.shot("30-problem");
    walk.click(0.5, 0.5);
    walk.expect(work->property("problem").toString().isEmpty(), "a tap takes the message away");
    Jobs::shutdown();
    return problems ? 1 : 0;
}
