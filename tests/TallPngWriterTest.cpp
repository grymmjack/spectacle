/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "TallPngWriter.h"

#include <QColorSpace>
#include <QImageReader>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TallPngWriterTest : public QObject
{
    Q_OBJECT

    static QImage picture(int width, int height)
    {
        QImage image(width, height, QImage::Format_RGBA8888_Premultiplied);
        image.fill(Qt::darkBlue);
        QPainter painter(&image);
        QRandomGenerator random(1);
        for (int i = 0; i < height; ++i) {
            painter.fillRect(random.bounded(width), random.bounded(height), 30, 9, QColor::fromRgb(random.generate()));
        }
        return image;
    }

private Q_SLOTS:
    void testPieces()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"tall.png"_s);
        auto source = picture(301, 40000);
        source.setColorSpace(QColorSpace::DisplayP3);
        TallPngWriter writer(path);
        int y = 0;
        for (int height : {30000, 1, 255, 256, 257, 700, 8531}) {
            QVERIFY(writer.append(source.copy(0, y, source.width(), height)));
            y += height;
        }
        QCOMPARE(y, source.height());
        QVERIFY(writer.finish());
        QCOMPARE(writer.size(), source.size());
        const QImage result(path);
        QCOMPARE(result.size(), source.size());
        QCOMPARE(result.colorSpace().primaries(), QColorSpace::Primaries::DciP3D65);
        QCOMPARE(result.convertToFormat(QImage::Format_RGB888), source.convertToFormat(QImage::Format_RGB888));
    }

    void testSizeIsKnownEarly()
    {
        // If Spectacle doesn't get to finish it, the file has the right size anyway.
        QTemporaryDir dir;
        const QString path = dir.filePath(u"unfinished.png"_s);
        TallPngWriter writer(path);
        QVERIFY(writer.append(picture(100, 500)));
        QVERIFY(writer.append(picture(100, 300)));
        QCOMPARE(QImageReader(path).size(), QSize(100, 800));
    }

    void testFailures()
    {
        QTemporaryDir dir;
        TallPngWriter missing(dir.filePath(u"no/such/folder.png"_s));
        QVERIFY(!missing.append(picture(10, 10)));
        QVERIFY(!missing.errorString().isEmpty());
        QVERIFY(!missing.finish());

        TallPngWriter width(dir.filePath(u"width.png"_s));
        QVERIFY(width.append(picture(100, 10)));
        QVERIFY(!width.append(picture(90, 10)));

        // Never overwrite another file.
        TallPngWriter again(dir.filePath(u"width.png"_s));
        QVERIFY(!again.append(picture(100, 10)));
    }
};

QTEST_GUILESS_MAIN(TallPngWriterTest)

#include "TallPngWriterTest.moc"
