/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "ScrollStitcher.h"

#include <QPainter>
#include <QRandomGenerator>
#include <QTest>

/**
 * Scrolls through a made-up page and checks that the stitched image is that page again.
 */
class ScrollStitcherTest : public QObject
{
    Q_OBJECT

private:
    static constexpr int Width = 700;
    static constexpr int ViewHeight = 500;

    // Words as small blocks, like text. Doesn't depend on installed fonts.
    static void drawText(QPainter &painter, const QRect &rect, quint32 seed, const QColor &color)
    {
        QRandomGenerator random(seed);
        for (int y = rect.top() + 6; y + 12 < rect.bottom(); y += 20) {
            if (random.bounded(6) == 0) {
                continue; // paragraph
            }
            for (int x = rect.left() + 10; x < rect.right() - 60; x += random.bounded(4, 9)) {
                for (int letter = random.bounded(2, 9); letter > 0; --letter, x += 7) {
                    painter.fillRect(x, y + random.bounded(4), random.bounded(1, 6), random.bounded(4, 10), color);
                }
            }
        }
    }

    static QImage page(int height, bool dark = false)
    {
        QImage image(Width, height, QImage::Format_RGBA8888_Premultiplied);
        image.fill(dark ? QColor(30, 30, 34) : QColor(Qt::white));
        QPainter painter(&image);
        drawText(painter, image.rect(), 1, dark ? QColor(200, 200, 200) : QColor(40, 40, 40));
        return image;
    }

    static QImage view(const QImage &page, int y)
    {
        return page.copy(0, y, Width, ViewHeight);
    }

private Q_SLOTS:
    void testPlain_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QList<int>>("positions");
        QTest::newRow("even steps") << false << QList<int>{0, 300, 600, 900, 1200, 1500};
        QTest::newRow("dark") << true << QList<int>{0, 300, 600, 900, 1200, 1500};
        QTest::newRow("uneven steps") << false << QList<int>{0, 15, 120, 430, 431, 860, 1290, 1500};
        QTest::newRow("starts in the middle") << false << QList<int>{777, 1100, 1500};
    }

    void testPlain()
    {
        QFETCH(bool, dark);
        QFETCH(QList<int>, positions);
        const auto source = page(2000, dark);
        ScrollStitcher stitcher;
        for (int y : positions) {
            QCOMPARE(stitcher.add(view(source, y)), ScrollStitcher::Added);
        }
        QCOMPARE(stitcher.add(view(source, positions.last())), ScrollStitcher::Unmoved);
        const int first = positions.first();
        QCOMPARE(stitcher.result(), source.copy(0, first, Width, positions.last() + ViewHeight - first));
        QCOMPARE(stitcher.size(), stitcher.result().size());
    }

    void testStickyParts()
    {
        // A header, a footer, a sidebar with text and a scroll bar; none of them scroll.
        const auto source = page(2000);
        const int header = 60;
        const int footer = 40;
        const int sidebar = 180;
        const int contentHeight = ViewHeight - header - footer;
        auto screenshot = [&](int y) {
            QImage image(Width, ViewHeight, source.format());
            QPainter painter(&image);
            painter.drawImage(QPoint(0, header), source, QRect(0, y, Width, contentHeight));
            painter.fillRect(0, header, sidebar, contentHeight, Qt::lightGray);
            drawText(painter, {0, header, sidebar, contentHeight}, 2, Qt::darkBlue);
            painter.fillRect(0, 0, Width, header, Qt::darkCyan);
            drawText(painter, {0, 0, Width, header}, 3, Qt::white);
            painter.fillRect(0, ViewHeight - footer, Width, footer, Qt::darkGreen);
            drawText(painter, {0, ViewHeight - footer, Width, footer}, 4, Qt::white);
            painter.fillRect(Width - 12, 0, 12, ViewHeight, Qt::gray);
            painter.fillRect(Width - 12, y * ViewHeight / 2000, 12, 100, Qt::black);
            return image;
        };
        ScrollStitcher stitcher;
        int last = 0;
        for (int y : {0, 20, 220, 440, 660, 900, 1140}) {
            QCOMPARE(stitcher.add(screenshot(y)), ScrollStitcher::Added);
            QCOMPARE(stitcher.lastShift(), last ? y - last : y);
            last = y;
        }
        const auto result = stitcher.result();
        QCOMPARE(result.height(), ViewHeight + last);
        // The content is complete, with the header and footer only at the ends.
        const QRect content(sidebar, header, Width - sidebar - 12, last + contentHeight);
        QCOMPARE(result.copy(content), source.copy(content.translated(0, -header)));
        QCOMPARE(result.copy(0, 0, Width - 12, header), screenshot(0).copy(0, 0, Width - 12, header));
        const QRect footerRect(0, ViewHeight - footer, Width - 12, footer);
        QCOMPARE(result.copy(footerRect.translated(0, last)), screenshot(0).copy(footerRect));
    }

    void testTakeTop_data()
    {
        QTest::addColumn<int>("footer");
        QTest::addColumn<int>("partHeight");
        QTest::newRow("plain") << 0 << 700;
        QTest::newRow("parts smaller than the view") << 0 << 130;
        QTest::newRow("footer") << 40 << 700;
        QTest::newRow("footer, small parts") << 40 << 130;
    }

    void testTakeTop()
    {
        QFETCH(int, footer);
        QFETCH(int, partHeight);
        const auto source = page(4000);
        const int contentHeight = ViewHeight - footer;
        ScrollStitcher whole;
        ScrollStitcher split;
        QList<QImage> parts;
        for (int y = 0; y <= 3200; y += 200) {
            QImage image = view(source, y);
            QPainter painter(&image);
            painter.fillRect(0, contentHeight, Width, footer, Qt::darkGreen);
            drawText(painter, {0, contentHeight, Width, footer}, 4, Qt::white);
            painter.end();
            QCOMPARE(whole.add(image), ScrollStitcher::Added);
            QCOMPARE(split.add(image), ScrollStitcher::Added);
            while (split.size().height() > partHeight + footer) {
                parts.append(split.takeTop(partHeight));
                QCOMPARE(parts.last().height(), partHeight);
            }
            QCOMPARE(split.totalHeight(), whole.totalHeight());
        }
        QVERIFY(parts.size() >= 4);
        parts.append(split.result());
        QCOMPARE(parts.last().size(), split.size());
        // Put together, the parts are the whole image: nothing lost, nothing repeated.
        const auto expected = whole.result();
        int y = 0;
        for (const auto &part : parts) {
            QCOMPARE(part, expected.copy(0, y, Width, part.height()));
            y += part.height();
        }
        QCOMPARE(y, expected.height());
        QCOMPARE(expected.copy(0, 0, Width, 3200 + contentHeight), source.copy(0, 0, Width, 3200 + contentHeight));
    }

    void testHighlightUnderPointer()
    {
        const auto source = page(2000);
        auto screenshot = [&](int y) {
            auto image = view(source, y);
            QPainter painter(&image);
            painter.setCompositionMode(QPainter::CompositionMode_Multiply);
            painter.fillRect(0, 110, Width, 30, QColor(200, 220, 255));
            return image;
        };
        ScrollStitcher stitcher;
        for (int y : {0, 250, 520, 800}) {
            QCOMPARE(stitcher.add(screenshot(y)), ScrollStitcher::Added);
        }
        QCOMPARE(stitcher.size(), QSize(Width, 800 + ViewHeight));
        // The highlight only shows on the first page: later ones contribute their lower part.
        const QRect rest(0, 140, Width, 1160);
        QCOMPARE(stitcher.result().copy(rest), source.copy(rest));
    }

    void testRepetitiveContent()
    {
        // Identical rows fit at every multiple of their height, so the expected shift decides.
        QImage source(Width, 2000, QImage::Format_RGBA8888_Premultiplied);
        source.fill(Qt::white);
        QPainter painter(&source);
        for (int y = 0; y < source.height(); y += 25) {
            painter.fillRect(0, y, Width, 1, Qt::black);
            painter.fillRect(20, y + 8, 80, 9, Qt::darkGray);
        }
        painter.end();
        ScrollStitcher stitcher;
        QCOMPARE(stitcher.add(view(source, 0)), ScrollStitcher::Added);
        QCOMPARE(stitcher.add(view(source, 310), 300), ScrollStitcher::Added);
        QCOMPARE(stitcher.lastShift(), 310);
    }

    void testLateContent_data()
    {
        QTest::addColumn<QList<bool>>("loaded");
        QTest::newRow("some") << QList<bool>{true, false, true, true, false, false, true, true};
        QTest::newRow("none, then all") << QList<bool>{false, false, false, false, false, false, false, true};
        QTest::newRow("last one late") << QList<bool>{true, true, true, true, true, true, true, false};
        QTest::newRow("every other time") << QList<bool>{false, true, false, true, false, true, false, true};
    }

    void testLateContent()
    {
        // Cards with a big picture and a little text, like a shop or game library.
        QFETCH(QList<bool>, loaded);
        constexpr int Card = 150;
        auto cards = [](bool pictures) {
            QImage image(Width, 2400, QImage::Format_RGBA8888_Premultiplied);
            image.fill(QColor(27, 40, 56));
            QPainter painter(&image);
            for (int i = 0; i < image.height() / Card; ++i) {
                const int y = i * Card;
                painter.fillRect(20, y, 640, Card - 10, QColor(22, 32, 45));
                drawText(painter, {330, y + 10, 200, 30}, i, Qt::white);
                painter.fillRect(340, y + 100, 90, 25, QColor(60, 70, 85)); // same on all cards
                if (pictures) {
                    QRandomGenerator random(i + 100);
                    for (int n = 0; n < 400; ++n) {
                        painter.fillRect(30 + random.bounded(260), y + 10 + random.bounded(110), 20, 10, QColor::fromRgb(random.generate()));
                    }
                }
            }
            return image;
        };
        const auto with = cards(true);
        const auto without = cards(false);
        const int step = 230;
        // At each position, the pictures may be missing in the part that is still visible at the next
        // one, where they have loaded.
        ScrollStitcher stitcher;
        int y = 0;
        for (bool isLoaded : loaded) {
            auto image = view(with, y);
            if (!isLoaded) {
                const int known = y == 0 ? step : ViewHeight - step;
                QPainter painter(&image);
                painter.setCompositionMode(QPainter::CompositionMode_Source);
                painter.drawImage(QPoint(0, known), without, QRect(0, y + known, Width, ViewHeight - known));
            }
            if (y > 0 && loaded.first(y / step).count(false) == 0) {
                QCOMPARE(stitcher.looksIncomplete(image), !isLoaded);
            }
            QCOMPARE(stitcher.add(image, y ? step : 0), ScrollStitcher::Added);
            if (y) {
                QCOMPARE(stitcher.lastShift(), step);
            }
            y += step;
        }
        if (!loaded.last()) {
            QCOMPARE(stitcher.add(view(with, y - step), step), ScrollStitcher::Unmoved);
            QVERIFY(stitcher.lastFilledIn() > 0);
        }
        const int height = y - step + ViewHeight;
        QCOMPARE(stitcher.result(), with.copy(0, 0, Width, height));
    }

    void testLatePlainPicture()
    {
        // A picture with little in it, only partly visible at first.
        auto source = page(1200);
        QPainter(&source).fillRect(0, 350, 400, 250, Qt::white);
        auto loaded = source;
        {
            QPainter painter(&loaded);
            painter.fillRect(20, 360, 360, 230, QColor(46, 110, 108));
            painter.setBrush(QColor(230, 20, 150));
            painter.setPen(Qt::NoPen);
            painter.drawEllipse(100, 400, 60, 60);
        }
        ScrollStitcher stitcher;
        QCOMPARE(stitcher.add(view(source, 0)), ScrollStitcher::Added);
        QCOMPARE(stitcher.add(view(loaded, 240), 240), ScrollStitcher::Added);
        QCOMPARE(stitcher.lastShift(), 240);
        QCOMPARE(stitcher.result(), loaded.copy(0, 0, Width, 740));
    }

    void testNoMatch()
    {
        const auto source = page(3000);
        ScrollStitcher stitcher;
        QCOMPARE(stitcher.add(view(source, 0)), ScrollStitcher::Added);
        // Scrolled past everything that was visible.
        QCOMPARE(stitcher.add(view(source, 900)), ScrollStitcher::NoMatch);
        // Scrolled back far enough: continues where it left off.
        QCOMPARE(stitcher.add(view(source, 350)), ScrollStitcher::Added);
        QCOMPARE(stitcher.result(), source.copy(0, 0, Width, 350 + ViewHeight));
    }

    void testBlinkingCursor()
    {
        const auto source = page(600);
        auto image = view(source, 50);
        QPainter(&image).fillRect(300, 200, 2, 18, Qt::black);
        ScrollStitcher stitcher;
        QCOMPARE(stitcher.add(view(source, 50)), ScrollStitcher::Added);
        QCOMPARE(stitcher.add(image), ScrollStitcher::Unmoved);
        QVERIFY(ScrollStitcher::isSame(view(source, 50), image));
        QVERIFY(!ScrollStitcher::isSame(view(source, 50), view(source, 51)));
    }

    void test4kSpeed()
    {
        QImage source(3840, 3400, QImage::Format_RGBA8888_Premultiplied);
        source.fill(Qt::white);
        QPainter painter(&source);
        drawText(painter, source.rect(), 5, Qt::black);
        painter.end();
        ScrollStitcher stitcher;
        QCOMPARE(stitcher.add(source.copy(0, 0, 3840, 2160)), ScrollStitcher::Added);
        const auto second = source.copy(0, 1240, 3840, 2160);
        QBENCHMARK_ONCE {
            QCOMPARE(stitcher.add(second), ScrollStitcher::Added);
        }
        QCOMPARE(stitcher.result(), source);
    }
};

QTEST_GUILESS_MAIN(ScrollStitcherTest)

#include "ScrollStitcherTest.moc"
