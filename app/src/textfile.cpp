// SPDX-License-Identifier: GPL-3.0-or-later
#include "textfile.h"
#include "jobs.h"

#include <QStringDecoder>

#include <cerrno>
#include <unistd.h>

namespace {

QByteArray readAt(int fd, qint64 offset, qint64 bytes, bool *failed)
{
    QByteArray out(bytes, Qt::Uninitialized);
    qint64 done = 0;
    while (done < bytes) {
        const ssize_t n = pread(fd, out.data() + done, size_t(bytes - done), off_t(offset + done));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            *failed = true;
        if (n <= 0)
            break;
        done += n;
    }
    out.truncate(done);
    return out;
}

// The bytes at the end that are the start of a character
int incomplete(const QByteArray &bytes)
{
    for (int back = 1; back <= 3 && back <= bytes.size(); ++back) {
        const uchar c = uchar(bytes[bytes.size() - back]);
        if ((c & 0xc0) == 0x80)
            continue;
        const int length = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        return length > back ? back : 0;
    }
    return 0;
}

bool isUtf8(const QByteArray &bytes)
{
    QStringDecoder decoder(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    Q_UNUSED(text)
    return !decoder.hasError();
}

// Control characters are seen, tabs are spaces.
QString clean(QStringView line)
{
    QString text;
    int column = 0;
    text.reserve(line.size());
    for (const QChar c : line) {
        if (c == QLatin1Char('\t')) {
            do
                text += QLatin1Char(' ');
            while (++column % 4 != 0);
        } else {
            text += c;
            ++column;
        }
    }
    return Path::shownText(text);
}

void addRows(QStringList &rows, QStringView line)
{
    if (line.endsWith(QLatin1Char('\r')))
        line.chop(1);
    while (line.size() > TextFile::RowLength) {
        qsizetype cut = TextFile::RowLength;
        const qsizetype space = line.left(cut).lastIndexOf(QLatin1Char(' '));
        if (space > cut / 2)
            cut = space + 1;
        else if (line[cut].isLowSurrogate() && line[cut - 1].isHighSurrogate())
            --cut;
        rows += clean(line.left(cut));
        line = line.mid(cut);
    }
    rows += clean(line);
}

}

TextFile::TextFile(Path::Fd fd, const struct stat &st)
    : m_fd(std::move(fd))
    , m_size(st.st_size)
    , m_modified(st.st_mtim)
{
    bool failed = false;
    const QByteArray head = readAt(m_fd.get(), 0, PieceBytes, &failed);
    int mark = 0;
    m_encoding = detect(head, &mark);
    m_start = mark;
}

TextFile::Encoding TextFile::detect(const QByteArray &head, int *mark)
{
    *mark = 0;
    if (head.startsWith("\xef\xbb\xbf")) {
        *mark = 3;
        return Encoding::Utf8;
    }
    if (head.startsWith("\xff\xfe")) {
        *mark = 2;
        return Encoding::Utf16LE;
    }
    if (head.startsWith("\xfe\xff")) {
        *mark = 2;
        return Encoding::Utf16BE;
    }
    return isUtf8(head.first(head.size() - incomplete(head))) ? Encoding::Utf8 : Encoding::Latin1;
}

bool TextFile::changed() const
{
    struct stat st;
    return fstat(m_fd.get(), &st) != 0 || st.st_size != m_size || st.st_mtim.tv_sec != m_modified.tv_sec
        || st.st_mtim.tv_nsec != m_modified.tv_nsec;
}

TextFile::Piece TextFile::read(qint64 start) const
{
    Piece piece;
    piece.start = start;
    QByteArray bytes = readAt(m_fd.get(), start, PieceBytes, &piece.failed);
    const int width = m_encoding == Encoding::Utf16LE || m_encoding == Encoding::Utf16BE ? 2 : 1;
    const bool last = bytes.size() < PieceBytes;

    // Up to the end of a line, if there is one, or of a character
    const auto isBreak = [&](qsizetype i) {
        if (width == 1)
            return bytes[i] == '\n';
        const int low = m_encoding == Encoding::Utf16LE ? 0 : 1;
        return bytes[i + low] == '\n' && bytes[i + 1 - low] == 0;
    };
    const qsizetype whole = bytes.size() - bytes.size() % width;
    qsizetype end = last ? bytes.size() : whole;
    qsizetype lastBreak = 0;
    int breaks = 0;
    for (qsizetype i = 0; i < whole; i += width) {
        if (!isBreak(i))
            continue;
        lastBreak = i + width;
        if (++breaks >= PieceRows) {
            break;
        }
    }
    if (breaks >= PieceRows || (!last && lastBreak > 0))
        end = lastBreak;
    else if (!last && m_encoding == Encoding::Utf8)
        end -= incomplete(bytes);
    else if (!last && width == 2 && end >= 4) {
        const int high = m_encoding == Encoding::Utf16LE ? 1 : 0;
        if ((uchar(bytes[end - 2 + high]) & 0xfc) == 0xd8)
            end -= 2;
    }
    if (end <= 0)
        end = bytes.size();
    piece.end = last && end == bytes.size();
    piece.next = start + end;
    bytes.truncate(end);

    static constexpr QStringConverter::Encoding encodings[] = {QStringConverter::Utf8, QStringConverter::Utf16LE,
                                                               QStringConverter::Utf16BE, QStringConverter::Latin1};
    QStringDecoder decoder(encodings[int(m_encoding)], QStringConverter::Flag::Stateless);
    const QString text = decoder.decode(bytes);
    qsizetype from = 0;
    while (from < text.size()) {
        const qsizetype to = text.indexOf(QLatin1Char('\n'), from);
        addRows(piece.rows, QStringView(text).mid(from, to < 0 ? -1 : to - from));
        if (to < 0)
            break;
        from = to + 1;
    }
    return piece;
}

TextModel::TextModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void TextModel::setHandle(const QString &handle)
{
    if (handle == m_handle)
        return;
    m_handle = handle;
    emit handleChanged();
    reload();
}

void TextModel::reload()
{
    const quint64 generation = ++m_generation;
    beginResetModel();
    m_pieces.clear();
    m_starts.clear();
    m_first = 0;
    m_file.reset();
    m_fileChanged = false;
    m_latin = false;
    m_state = QStringLiteral("reading");
    endResetModel();
    m_reading = true;
    emit changed();

    struct Result
    {
        std::shared_ptr<const TextFile> file;
        TextFile::Piece piece;
        Path::Problem problem;
    };
    const bool running = Jobs::run(this, [this, generation, path = Path::raw(m_handle)]() -> Jobs::Done {
        auto result = std::make_shared<Result>();
        struct stat st;
        Path::Fd fd = Path::openRegular(path, &st, &result->problem);
        if (fd.valid()) {
            result->file = std::make_shared<TextFile>(std::move(fd), st);
            result->piece = result->file->read(result->file->start());
        }
        return [this, generation, result] {
            if (generation != m_generation)
                return;
            m_reading = false;
            m_file = result->file;
            if (!m_file) {
                m_state = Path::word(result->problem);
            } else if (result->piece.failed && result->piece.rows.isEmpty()) {
                m_state = QStringLiteral("other");
            } else if (result->piece.rows.isEmpty()) {
                m_state = QStringLiteral("empty");
            } else {
                m_state = QStringLiteral("ready");
                m_latin = m_file->encoding() == TextFile::Encoding::Latin1;
                m_starts = {result->piece.start};
                apply(result->piece, true);
            }
            emit changed();
        };
    });
    if (!running) {
        m_reading = false;
        m_state = QStringLiteral("busy");
        emit changed();
    }
}

void TextModel::read(qint64 start, bool atEnd)
{
    m_reading = Jobs::run(this, [this, generation = m_generation, file = m_file, start, atEnd]() -> Jobs::Done {
        auto piece = std::make_shared<TextFile::Piece>(file->read(start));
        const bool fileChanged = file->changed();
        return [this, generation, piece, atEnd, fileChanged] {
            if (generation != m_generation)
                return;
            m_reading = false;
            m_fileChanged = m_fileChanged || fileChanged;
            apply(*piece, atEnd);
            emit changed();
        };
    });
}

void TextModel::apply(const TextFile::Piece &piece, bool atEnd)
{
    if (atEnd) {
        const int row = rowCount();
        if (!piece.rows.isEmpty())
            beginInsertRows(QModelIndex(), row, row + int(piece.rows.size()) - 1);
        m_pieces.push_back(piece);
        if (!piece.rows.isEmpty())
            endInsertRows();
        if (!piece.end && m_starts.size() == m_first + m_pieces.size())
            m_starts.push_back(piece.next);
        if (int(m_pieces.size()) > MostPieces) {
            const int rows = int(m_pieces.front().rows.size());
            if (rows > 0)
                beginRemoveRows(QModelIndex(), 0, rows - 1);
            m_pieces.pop_front();
            ++m_first;
            if (rows > 0)
                endRemoveRows();
        }
        return;
    }
    if (!piece.rows.isEmpty())
        beginInsertRows(QModelIndex(), 0, int(piece.rows.size()) - 1);
    m_pieces.push_front(piece);
    --m_first;
    if (!piece.rows.isEmpty())
        endInsertRows();
    if (int(m_pieces.size()) > MostPieces) {
        const int rows = int(m_pieces.back().rows.size());
        const int total = rowCount();
        if (rows > 0)
            beginRemoveRows(QModelIndex(), total - rows, total - 1);
        m_pieces.pop_back();
        if (rows > 0)
            endRemoveRows();
    }
}

void TextModel::later()
{
    if (m_reading || !m_file || atEnd())
        return;
    read(m_pieces.back().next, true);
}

void TextModel::earlier()
{
    if (m_reading || !m_file || atStart())
        return;
    read(m_starts[m_first - 1], false);
}

int TextModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    qsizetype rows = 0;
    for (const TextFile::Piece &piece : m_pieces)
        rows += piece.rows.size();
    return int(rows);
}

QVariant TextModel::data(const QModelIndex &index, int role) const
{
    if (role != Qt::DisplayRole)
        return QVariant();
    qsizetype row = index.row();
    for (const TextFile::Piece &piece : m_pieces) {
        if (row < piece.rows.size())
            return row < 0 ? QVariant() : QVariant(piece.rows[row]);
        row -= piece.rows.size();
    }
    return QVariant();
}

QHash<int, QByteArray> TextModel::roleNames() const
{
    return {{Qt::DisplayRole, "line"}};
}

qreal TextModel::placeOf(int row) const
{
    if (!m_file || m_file->size() <= 0)
        return 0;
    qsizetype left = row;
    for (const TextFile::Piece &piece : m_pieces) {
        if (left < piece.rows.size()) {
            const qreal share = piece.rows.size() > 1 ? qreal(left) / qreal(piece.rows.size()) : 0;
            return qBound(0.0, (qreal(piece.start) + share * qreal(piece.next - piece.start)) / qreal(m_file->size()), 1.0);
        }
        left -= piece.rows.size();
    }
    return 1;
}
