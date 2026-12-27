/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include <QFile>
#include <QImage>

#include <zlib.h>

/**
 * Writes a PNG file from top to bottom while its height is not known yet.
 *
 * For images that are too tall to have in memory, or for QImageWriter. The size in the file is
 * updated after each append(), so if something goes wrong, what has been written isn't lost.
 */
class TallPngWriter
{
public:
    explicit TallPngWriter(const QString &fileName);
    ~TallPngWriter();
    Q_DISABLE_COPY_MOVE(TallPngWriter)

    /// Add rows at the bottom. All images must have the same width. Returns false on failure.
    bool append(const QImage &image);

    /// Complete the file. Returns false if that or anything before failed.
    bool finish();

    QSize size() const;
    QString fileName() const;
    QString errorString() const;

private:
    bool begin(const QImage &image);
    bool writeChunk(const char *type, const QByteArray &data);
    bool writeHeader();
    bool compress(const QByteArray &data, int flush);

    QFile m_file;
    z_stream m_stream = {};
    bool m_streamReady = false;
    bool m_ok = true;
    int m_width = 0;
    int m_height = 0;
    QByteArray m_previousRow;
};
