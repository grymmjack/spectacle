/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationDocument.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using Tool = AnnotationTool::Tool;

class MagnifierTest : public QObject
{
    Q_OBJECT

    // Every pixel has its own color.
    static QImage picture(qreal dpr = 1)
    {
        QImage image(400, 300, QImage::Format_RGBA8888_Premultiplied);
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                image.setPixelColor(x, y, QColor(x % 256, y % 256, (x / 256) * 100 + 50));
            }
        }
        image.setDevicePixelRatio(dpr);
        return image;
    }

    static void drag(AnnotationDocument &doc, Tool tool, QPointF from, QPointF to, AnnotationDocument::ContinueOptions options = {})
    {
        doc.tool()->setType(tool);
        doc.beginItem(from);
        doc.continueItem(to, options);
        doc.finishItem();
        doc.deselectItem();
    }

    static void moveBy(AnnotationDocument &doc, QPointF at, qreal dx, qreal dy)
    {
        doc.selectItem(QRectF(at - QPointF(1, 1), QSizeF(2, 2)));
        QVERIFY(doc.selectedItemWrapper()->hasSelection());
        doc.selectedItemWrapper()->transform(dx, dy);
        doc.selectedItemWrapper()->commitChanges();
        doc.deselectItem();
    }

    // A box with 3x zoom of (20,20 30x20). It's placed to the right: x = 50 + 24, y centered on 30
    // but within the picture.
    static constexpr QRect Lens{74, 0, 90, 60};
    void makeBox(AnnotationDocument &doc)
    {
        doc.tool()->setType(Tool::MagnifierTool);
        doc.tool()->setZoom(3);
        doc.tool()->setRoundLens(false);
        doc.tool()->setStrokeWidth(2);
        doc.tool()->setShadow(false);
        drag(doc, Tool::MagnifierTool, {20, 20}, {50, 40});
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void magnifiesPixels()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        makeBox(doc);
        const auto result = doc.renderToImage();
        for (int y = 3; y < Lens.height() - 3; ++y) {
            for (int x = 3; x < Lens.width() - 3; ++x) {
                QCOMPARE(result.pixelColor(Lens.x() + x, Lens.y() + y), QColor(20 + x / 3, 20 + y / 3, 50));
            }
        }
        // The outline of the source, the line, and unchanged surroundings
        QCOMPARE(result.pixelColor(20, 30), doc.tool()->strokeColor());
        QCOMPARE(result.pixelColor(62, 30), doc.tool()->strokeColor());
        QCOMPARE(result.pixelColor(30, 30), QColor(30, 30, 50));
        QCOMPARE(result.pixelColor(300, 200), picture().pixelColor(300, 200));
    }

    void highDpi()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture(2));
        makeBox(doc);
        const auto result = doc.renderToImage();
        // Logical (20,20) is pixel (40,40), and each pixel becomes 3x3 pixels.
        for (int y = 9; y < 110; ++y) {
            for (int x = 9; x < 170; ++x) {
                QCOMPARE(result.pixelColor(Lens.x() * 2 + x, y), QColor(40 + x / 3, 40 + y / 3, 50));
            }
        }
    }

    void showsAnnotations_data()
    {
        QTest::addColumn<bool>("before");
        QTest::newRow("added before") << true;
        QTest::newRow("added after") << false;
    }
    void showsAnnotations()
    {
        QFETCH(bool, before);
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        auto annotate = [&] {
            doc.tool()->setType(Tool::RectangleTool);
            doc.tool()->setFillColor(Qt::green);
            doc.tool()->setStrokeColor(Qt::green);
            doc.tool()->setShadow(false);
            drag(doc, Tool::RectangleTool, {30, 26}, {40, 34});
        };
        if (before) {
            annotate();
        }
        makeBox(doc);
        doc.renderToImage(); // So only what needs to is repainted below
        if (!before) {
            annotate();
        }
        const auto result = doc.renderToImage();
        QCOMPARE(result.pixelColor(35, 30), QColor(Qt::green));
        QCOMPARE(result.pixelColor(Lens.x() + 45, Lens.y() + 30), QColor(Qt::green));
        QCOMPARE(result.pixelColor(Lens.x() + 9, Lens.y() + 9), QColor(23, 23, 50));
        if (!before) {
            doc.undo();
            QCOMPARE(doc.renderToImage().pixelColor(Lens.x() + 45, Lens.y() + 30), QColor(35, 30, 50));
        }
    }

    // Otherwise it would reveal what the user wanted to hide.
    void laterBlurIsMagnified_data()
    {
        QTest::addColumn<int>("tool");
        QTest::newRow("blur") << int(Tool::BlurTool);
        QTest::newRow("pixelate") << int(Tool::PixelateTool);
    }
    void laterBlurIsMagnified()
    {
        QFETCH(int, tool);
        auto image = picture();
        for (int y = 0; y < 100; ++y) {
            for (int x = 0; x < 60; ++x) {
                image.setPixelColor(x, y, (x + y) % 2 ? Qt::white : Qt::black);
            }
        }
        AnnotationDocument doc;
        doc.setBaseImage(image);
        makeBox(doc);
        doc.renderToImage();
        drag(doc, Tool(tool), {10, 10}, {60, 50});
        const auto result = doc.renderToImage();
        for (int x = 10; x < 80; ++x) {
            const auto gray = result.pixelColor(Lens.x() + x, Lens.y() + 30).red();
            QVERIFY2(gray > 60 && gray < 195, qPrintable(QString::number(gray)));
        }
    }

    // Blurring the lens and the source at once: each needs an image of the other.
    void blurOverEverything()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        makeBox(doc);
        drag(doc, Tool::BlurTool, {0, 0}, {200, 100});
        makeBox(doc);
        drag(doc, Tool::HighlighterTool, {10, 30}, {150, 35});
        QVERIFY(!doc.renderToImage().isNull());
    }

    void moveLensAndSource()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        makeBox(doc);
        doc.renderToImage();
        moveBy(doc, Lens.center(), 100, 150);
        auto result = doc.renderToImage();
        QCOMPARE(result.pixelColor(Lens.x() + 100 + 45, Lens.y() + 150 + 30), QColor(35, 30, 50));
        QCOMPARE(result.pixelColor(Lens.x() + 45, Lens.y() + 10), picture().pixelColor(Lens.x() + 45, Lens.y() + 10));

        moveBy(doc, {35, 30}, 0, 100);
        result = doc.renderToImage();
        QCOMPARE(result.pixelColor(Lens.x() + 100 + 45, Lens.y() + 150 + 30), QColor(35, 130, 50));
        QCOMPARE(result.pixelColor(20, 30), picture().pixelColor(20, 30));

        doc.undo();
        doc.undo();
        QCOMPARE(doc.renderToImage().pixelColor(Lens.x() + 45, Lens.y() + 30), QColor(35, 30, 50));
    }

    void resizeAndZoom()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        makeBox(doc);
        auto wrapper = doc.selectedItemWrapper();
        doc.selectItem(QRectF(Lens.center(), QSizeF(1, 1)));
        QVERIFY(wrapper->options().testFlag(AnnotationTool::MagnifierOption));
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(Lens));
        // Resizing shows more at the same zoom
        wrapper->transform(30, 0, Qt::RightEdge);
        wrapper->commitChanges();
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(74, 0, 120, 60));
        QCOMPARE(wrapper->zoom(), 3);
        QCOMPARE(doc.renderToImage().pixelColor(74 + 60, 30), QColor(35, 30, 50));
        QCOMPARE(doc.renderToImage().pixelColor(74 + 10, 10), QColor(18, 23, 50));
        // Zooming shows the same, larger
        wrapper->setZoom(4);
        wrapper->commitChanges();
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(54, -10, 160, 80));
        QCOMPARE(doc.renderToImage().pixelColor(54 + 81, 31), QColor(35, 30, 50));
        wrapper->setRoundLens(true);
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(54, -10, 160, 80));
        // A corner isn't covered anymore
        QCOMPARE(doc.renderToImage().pixelColor(212, 68), picture().pixelColor(212, 68));
    }

    void placement_data()
    {
        QTest::addColumn<QRectF>("source");
        QTest::addColumn<QRectF>("bounds");
        QTest::newRow("top left") << QRectF(5, 5, 30, 20) << QRectF();
        QTest::newRow("right edge") << QRectF(365, 100, 30, 20) << QRectF();
        QTest::newRow("bottom right") << QRectF(365, 275, 30, 20) << QRectF();
        QTest::newRow("wide") << QRectF(20, 100, 120, 10) << QRectF();
        QTest::newRow("selected region") << QRectF(110, 110, 30, 20) << QRectF(100, 100, 150, 100);
        QTest::newRow("less zoom needed") << QRectF(100, 100, 150, 100) << QRectF();
        QTest::newRow("upwards") << QRectF(100, 100, 30, 20) << QRectF();
    }
    void placement()
    {
        QFETCH(QRectF, source);
        QFETCH(QRectF, bounds);
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.setPlacementBounds(bounds);
        doc.tool()->setType(Tool::MagnifierTool);
        doc.tool()->setZoom(3);
        const bool up = qstrcmp(QTest::currentDataTag(), "upwards") == 0;
        drag(doc, Tool::MagnifierTool, up ? source.bottomRight() : source.topLeft(), up ? source.topLeft() : source.bottomRight());
        doc.selectItem(QRectF(source.center(), QSizeF(1, 1)));
        QVERIFY(doc.selectedItemWrapper()->hasSelection());
        const auto lens = doc.selectedItemWrapper()->mousePath().boundingRect();
        const auto within = bounds.isNull() ? doc.canvasRect() : bounds;
        QVERIFY2(within.adjusted(-.01, -.01, .01, .01).contains(lens), qPrintable(QDebug::toString(lens)));
        if (qstrcmp(QTest::currentDataTag(), "less zoom needed")) {
            QCOMPARE(lens.size(), source.size() * 3);
            QVERIFY(!lens.intersects(source));
        }
    }

    void clickAddsNothing()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.tool()->setType(Tool::MagnifierTool);
        doc.beginItem({100, 100});
        doc.finishItem();
        QVERIFY(!doc.isCurrentItemValid());
        doc.popCurrentItem();
        QCOMPARE(doc.undoStackDepth(), 0);
    }

    void withinCrop()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        makeBox(doc);
        doc.cropCanvas(QRectF(60, 0, 200, 100)); // The source is outside
        QCOMPARE(doc.renderToImage().pixelColor(Lens.x() - 60 + 45, 30), QColor(35, 30, 50));
    }
};

QTEST_MAIN(MagnifierTest)

#include "MagnifierTest.moc"
