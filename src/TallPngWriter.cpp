/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "TallPngWriter.h"

#include <QColorSpace>
#include <QtEndian>

#include <cstdlib>

static constexpr int BytesPerPixel = 3;
static constexpr int CompressionLevel = 5;

static QByteArray bigEndian(quint32 value)
{
    QByteArray bytes(4, Qt::Uninitialized);
    qToBigEndian(value, bytes.data());
    return bytes;
}

TallPngWriter::TallPngWriter(const QString &fileName)
    : m_file(fileName)
{
}

TallPngWriter::~TallPngWriter()
{
    if (m_streamReady) {
        deflateEnd(&m_stream);
    }
}

bool TallPngWriter::writeChunk(const char *type, const QByteArray &data)
{
    const QByteArray body = QByteArray(type, 4) + data;
    const auto checksum = crc32(0, reinterpret_cast<const Bytef *>(body.constData()), body.size());
    const QByteArray chunk = bigEndian(data.size()) + body + bigEndian(checksum);
    return m_file.write(chunk) == chunk.size();
}

bool TallPngWriter::writeHeader()
{
    // 8 bits per channel, RGB, no interlacing. Always at the start, after the signature.
    const auto position = m_file.pos();
    const bool ok = m_file.seek(8) && writeChunk("IHDR", bigEndian(m_width) + bigEndian(m_height) + QByteArray("\x08\x02\x00\x00\x00", 5));
    return (position <= 8 || m_file.seek(position)) && ok;
}

bool TallPngWriter::begin(const QImage &image)
{
    if (!m_file.open(QFile::WriteOnly | QFile::NewOnly)) {
        return false;
    }
    m_width = image.width();
    m_previousRow = QByteArray(qsizetype(m_width) * BytesPerPixel, 0);
    if (m_file.write("\x89PNG\r\n\x1a\n", 8) != 8 || !writeHeader()) {
        return false;
    }
    const auto colorSpace = image.colorSpace();
    if (colorSpace == QColorSpace(QColorSpace::SRgb)) {
        if (!writeChunk("sRGB", QByteArray(1, 0))) {
            return false;
        }
    } else if (const auto profile = colorSpace.iccProfile(); colorSpace.isValid() && !profile.isEmpty()) {
        // Without the size that qCompress() puts in front.
        if (!writeChunk("iCCP", QByteArray("profile\0\0", 9) + qCompress(profile).sliced(4))) {
            return false;
        }
    }
    m_streamReady = deflateInit(&m_stream, CompressionLevel) == Z_OK;
    return m_streamReady;
}

bool TallPngWriter::compress(const QByteArray &data, int flush)
{
    QByteArray out(1 << 20, Qt::Uninitialized);
    m_stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    m_stream.avail_in = data.size();
    do {
        m_stream.next_out = reinterpret_cast<Bytef *>(out.data());
        m_stream.avail_out = out.size();
        if (deflate(&m_stream, flush) == Z_STREAM_ERROR) {
            return false;
        }
        const auto size = out.size() - m_stream.avail_out;
        if (size > 0 && !writeChunk("IDAT", out.first(size))) {
            return false;
        }
    } while (m_stream.avail_out == 0);
    return true;
}

bool TallPngWriter::append(const QImage &image)
{
    if (!m_ok || image.isNull()) {
        return m_ok;
    }
    if (!m_file.isOpen() && !begin(image)) {
        return m_ok = false;
    }
    if (image.width() != m_width) {
        return m_ok = false;
    }
    // Go through it in slices, to not need the memory for another copy of all of it.
    constexpr int SliceHeight = 256;
    const qsizetype rowSize = qsizetype(m_width) * BytesPerPixel;
    QByteArray up(rowSize, Qt::Uninitialized);
    QByteArray sub(rowSize, Qt::Uninitialized);
    for (int top = 0; top < image.height(); top += SliceHeight) {
        const QImage slice = image.copy(0, top, m_width, std::min(SliceHeight, image.height() - top)).convertToFormat(QImage::Format_RGB888);
        QByteArray filtered;
        filtered.reserve((rowSize + 1) * slice.height());
        for (int y = 0; y < slice.height(); ++y) {
            // Store the difference to the pixel above or to the left, whichever is smaller.
            const auto row = reinterpret_cast<const char *>(slice.constScanLine(y));
            qint64 upCost = 0;
            qint64 subCost = 0;
            for (qsizetype i = 0; i < rowSize; ++i) {
                up[i] = char(row[i] - m_previousRow[i]);
                sub[i] = char(row[i] - (i < BytesPerPixel ? 0 : row[i - BytesPerPixel]));
                upCost += std::abs(int(static_cast<signed char>(up[i])));
                subCost += std::abs(int(static_cast<signed char>(sub[i])));
            }
            filtered.append(upCost <= subCost ? '\x02' : '\x01');
            filtered.append(upCost <= subCost ? up : sub);
            m_previousRow = QByteArray(row, rowSize);
        }
        if (!compress(filtered, Z_NO_FLUSH)) {
            return m_ok = false;
        }
    }
    m_height += image.height();
    m_ok = writeHeader() && m_file.flush();
    return m_ok;
}

bool TallPngWriter::finish()
{
    if (m_streamReady) {
        // Also after a failure, to leave a file as good as possible.
        const bool complete = compress({}, Z_FINISH) && writeChunk("IEND", {}) && m_file.flush();
        m_ok = m_ok && complete;
        deflateEnd(&m_stream);
        m_streamReady = false;
    }
    m_file.close();
    return m_ok && m_height > 0;
}

QSize TallPngWriter::size() const
{
    return {m_width, m_height};
}

QString TallPngWriter::fileName() const
{
    return m_file.fileName();
}

QString TallPngWriter::errorString() const
{
    return m_file.errorString();
}
