/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationDocument.h"

#include <KLocalizedString>
#include <QStandardPaths>
#include <QTest>

using Tool = AnnotationTool::Tool;
using Dimensions = Traits::Dimensions;

class DimensionsTest : public QObject
{
    Q_OBJECT

    static QImage picture(qreal dpr = 1)
    {
        QImage image(600, 400, QImage::Format_RGBA8888_Premultiplied);
        image.fill(Qt::gray);
        image.setDevicePixelRatio(dpr);
        return image;
    }

    static void drag(AnnotationDocument &doc, QPointF from, QPointF to, AnnotationDocument::ContinueOptions options = {})
    {
        doc.tool()->setType(Tool::DimensionsTool);
        doc.tool()->setStrokeWidth(2);
        doc.tool()->setShadow(false);
        doc.beginItem(from);
        doc.continueItem(to, options);
        doc.finishItem();
        doc.deselectItem();
    }

    // Select what is at the position and get the measured area.
    static QRectF select(AnnotationDocument &doc, QPointF at)
    {
        doc.selectItem(QRectF(at - QPointF(1, 1), QSizeF(2, 2)));
        return doc.selectedItemWrapper()->mousePath().boundingRect();
    }

    static QStringList texts(const Dimensions &dimensions, const QRectF &rect)
    {
        QStringList list;
        for (const auto &label : dimensions.labels(rect, 2)) {
            list << label.text;
        }
        return list;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("spectacle");
    }

    void outlineDoesNotCoverMeasuredArea()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        drag(doc, {200, 150}, {320, 230});
        const auto result = doc.renderToImage();
        const auto color = doc.tool()->strokeColor();
        const auto gray = picture().pixelColor(0, 0);
        for (int y = 150; y < 230; ++y) {
            for (int x = 200; x < 320; ++x) {
                QCOMPARE(result.pixelColor(x, y), gray);
            }
        }
        for (int i = 1; i <= 2; ++i) {
            QCOMPARE(result.pixelColor(200 - i, 190), color);
            QCOMPARE(result.pixelColor(319 + i, 190), color);
            QCOMPARE(result.pixelColor(260, 150 - i), color);
            QCOMPARE(result.pixelColor(260, 229 + i), color);
        }
        QCOMPARE(result.pixelColor(197, 190), gray);
        // There is text on the labels
        for (const auto &label : Dimensions{1, doc.canvasRect()}.labels({200, 150, 120, 80}, 2)) {
            bool white = false;
            const auto r = label.rect.toRect();
            for (int y = r.top(); y <= r.bottom(); ++y) {
                for (int x = r.left(); x <= r.right(); ++x) {
                    white |= result.pixelColor(x, y).green() > 200;
                }
            }
            QVERIFY(white);
        }
    }

    void countsImagePixels()
    {
        const QRectF bounds(0, 0, 600, 400);
        QCOMPARE(texts({1, bounds}, {200, 150, 120, 80}), QStringList({QStringLiteral("120 px"), QStringLiteral("80 px")}));
        QCOMPARE(texts({2, bounds}, {200, 150, 120, 80}), QStringList({QStringLiteral("240 px"), QStringLiteral("160 px")}));
        QCOMPARE(texts({1, {0, 0, 9000, 9000}}, {200, 150, 1920, 1080}), QStringList({QStringLiteral("1920 px"), QStringLiteral("1080 px")}));
        QCOMPARE(texts({1, bounds}, {200, 150, 12, 8}), QStringList({QStringLiteral("12 × 8 px")}));
        const Dimensions scaled{1.25, bounds};
        const auto rect = scaled.snapped({100.3, 100.3, 80.1, 40});
        QCOMPARE(scaled.pixelSize(rect), QSize(100, 50));
        QCOMPARE(rect.left() * 1.25, std::round(rect.left() * 1.25));
    }

    void labelsStayInBoundsApartAndOutside_data()
    {
        QTest::addColumn<QRectF>("rect");
        QTest::addColumn<bool>("outside");
        QTest::newRow("middle") << QRectF(200, 150, 120, 80) << true;
        QTest::newRow("top left") << QRectF(0, 0, 120, 80) << true;
        QTest::newRow("bottom right") << QRectF(480, 320, 120, 80) << true;
        QTest::newRow("small, in a corner") << QRectF(0, 0, 5, 5) << true;
        QTest::newRow("small, in the other") << QRectF(595, 395, 5, 5) << true;
        QTest::newRow("flat") << QRectF(100, 100, 300, 1) << true;
        QTest::newRow("narrow") << QRectF(100, 100, 1, 200) << true;
        QTest::newRow("everything") << QRectF(0, 0, 600, 400) << false;
    }
    void labelsStayInBoundsApartAndOutside()
    {
        QFETCH(QRectF, rect);
        QFETCH(bool, outside);
        const QRectF bounds(0, 0, 600, 400);
        const auto labels = Dimensions{1, bounds}.labels(rect, 2);
        for (const auto &label : labels) {
            QVERIFY2(bounds.contains(label.rect), qPrintable(QDebug::toString(label.rect)));
            QCOMPARE(!label.rect.intersects(rect), outside);
        }
        QVERIFY(labels.size() == 1 || !labels[0].rect.intersects(labels[1].rect));
    }

    void dragging()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        drag(doc, {320.4, 229.6}, {200.2, 150.3}); // Upwards
        QCOMPARE(select(doc, {250, 200}), QRectF(200, 150, 120, 80));
        drag(doc, {20, 300}, {120, 300}); // Only the width
        QCOMPARE(select(doc, {60, 300}), QRectF(20, 300, 100, 1));
        drag(doc, {400, 100}, {440, 110}, AnnotationDocument::ContinueOption::SnapAngle);
        QCOMPARE(select(doc, {420, 120}), QRectF(400, 100, 40, 40));
    }

    void clickAddsNothing()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.tool()->setType(Tool::DimensionsTool);
        doc.beginItem({100, 100});
        doc.continueItem({101, 100});
        doc.finishItem();
        QVERIFY(!doc.isCurrentItemValid());
        doc.popCurrentItem();
        QCOMPARE(doc.undoStackDepth(), 0);
    }

    void moveAndResize()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        drag(doc, {200, 150}, {320, 230});
        select(doc, {250, 200});
        auto wrapper = doc.selectedItemWrapper();
        // In steps, like a mouse. Each is relative to the start.
        wrapper->transform(3.4, 0);
        wrapper->transform(10.4, 20.3);
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(210, 170, 120, 80));
        wrapper->commitChanges();
        wrapper->transform(-5, 0, Qt::LeftEdge);
        wrapper->transform(-15.2, 0, Qt::LeftEdge);
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(195, 170, 135, 80));
        wrapper->commitChanges();
        // Past the other edge
        wrapper->transform(0, -100, Qt::BottomEdge);
        QCOMPARE(wrapper->mousePath().boundingRect(), QRectF(195, 150, 135, 20));
        wrapper->commitChanges();
        doc.deselectItem();
        doc.undo();
        doc.undo();
        doc.undo();
        QCOMPARE(select(doc, {250, 200}), QRectF(200, 150, 120, 80));
        doc.deselectItem();
        doc.undo();
        QCOMPARE(doc.renderToImage(), picture().convertToFormat(doc.renderToImage().format()));
    }

    void movingKeepsSize()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture(1.25));
        drag(doc, {10, 10}, {90, 50});
        select(doc, {50, 30});
        auto wrapper = doc.selectedItemWrapper();
        for (qreal d = -30; d < 200; d += 0.1) {
            wrapper->transform(d, d);
            const auto rect = wrapper->mousePath().boundingRect();
            QCOMPARE((Dimensions{1.25, {}}.pixelSize(rect)), QSize(100, 50));
            QVERIFY(std::abs(rect.left() * 1.25 - std::round(rect.left() * 1.25)) < 1e-6);
        }
    }

    // Labels move to where the crop doesn't cut them off when moving the box after it.
    void moveAfterCrop()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        drag(doc, {200, 150}, {320, 230});
        doc.cropCanvas(QRectF(190, 140, 200, 150));
        select(doc, {250, 200});
        doc.selectedItemWrapper()->transform(1, 0);
        doc.selectedItemWrapper()->commitChanges();
        doc.deselectItem();
        const auto result = doc.renderToImage();
        const auto label = Dimensions{1, doc.canvasRect()}.labels({201, 150, 120, 80}, 2).constFirst().rect;
        QVERIFY(label.top() > 230);
        QCOMPARE(result.pixelColor((label.topLeft() - doc.canvasRect().topLeft()).toPoint() + QPoint(4, 2)), doc.tool()->strokeColor());
    }

    void sample()
    {
        const auto path = qEnvironmentVariable("DIMENSIONS_SAMPLE");
        if (path.isEmpty()) {
            QSKIP("Set DIMENSIONS_SAMPLE to a file name to save a picture");
        }
        AnnotationDocument doc;
        auto image = picture();
        image.fill(QColor(245, 245, 245));
        doc.setBaseImage(image);
        drag(doc, {60, 60}, {260, 180});
        drag(doc, {400, 80}, {412, 88});
        drag(doc, {0, 300}, {150, 400});
        doc.tool()->setStrokeColor(Qt::yellow);
        drag(doc, {330, 200}, {600, 330});
        doc.tool()->setStrokeColor(Qt::red);
        drag(doc, {200, 370}, {500, 370});
        QVERIFY(doc.renderToImage().save(path));
    }
};

QTEST_MAIN(DimensionsTest)

#include "DimensionsTest.moc"
