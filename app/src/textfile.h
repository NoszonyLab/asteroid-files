// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "path.h"

#include <QAbstractListModel>
#include <QStringList>

#include <deque>
#include <memory>

// A file read in pieces
class TextFile
{
public:
    static constexpr int PieceBytes = 64 * 1024;
    static constexpr int PieceRows = 1000;
    static constexpr int RowLength = 400;

    enum class Encoding { Utf8, Utf16LE, Utf16BE, Latin1 };

    struct Piece
    {
        qint64 start = 0;
        qint64 next = 0; // where the piece after it starts
        QStringList rows;
        bool end = false;
        bool failed = false;
    };

    TextFile(Path::Fd fd, const struct stat &st);

    qint64 size() const { return m_size; }
    Encoding encoding() const { return m_encoding; }
    // Where the text starts, behind the byte order mark
    qint64 start() const { return m_start; }
    bool changed() const;
    // Same start, same piece
    Piece read(qint64 start) const;

    static Encoding detect(const QByteArray &head, int *mark);

private:
    Path::Fd m_fd;
    qint64 m_size;
    struct timespec m_modified;
    Encoding m_encoding = Encoding::Utf8;
    qint64 m_start = 0;
};

// The rows of the few pieces around what is seen
class TextModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString handle READ handle WRITE setHandle NOTIFY handleChanged)
    // reading, ready, empty or a problem
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(bool atStart READ atStart NOTIFY changed)
    Q_PROPERTY(bool atEnd READ atEnd NOTIFY changed)
    Q_PROPERTY(bool fileChanged READ fileChanged NOTIFY changed)
    Q_PROPERTY(bool latin READ latin NOTIFY changed)

public:
    static constexpr int MostPieces = 4;

    explicit TextModel(QObject *parent = nullptr);

    QString handle() const { return m_handle; }
    void setHandle(const QString &handle);
    QString state() const { return m_state; }
    bool atStart() const { return m_pieces.empty() || m_first == 0; }
    bool atEnd() const { return m_pieces.empty() || m_pieces.back().end; }
    bool fileChanged() const { return m_fileChanged; }
    bool latin() const { return m_latin; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Where in the file a row is, 0 to 1
    Q_INVOKABLE qreal placeOf(int row) const;
    Q_INVOKABLE void later();
    Q_INVOKABLE void earlier();
    Q_INVOKABLE void reload();

signals:
    void handleChanged();
    void changed();

private:
    void read(qint64 start, bool atEnd);
    void apply(const TextFile::Piece &piece, bool atEnd);

    QString m_handle;
    QString m_state = QStringLiteral("reading");
    std::shared_ptr<const TextFile> m_file;
    std::deque<TextFile::Piece> m_pieces;
    // The starts of the pieces up to the last one read, and which of them is the first of m_pieces
    std::vector<qint64> m_starts;
    size_t m_first = 0;
    quint64 m_generation = 0;
    bool m_reading = false;
    bool m_fileChanged = false;
    bool m_latin = false;
};
