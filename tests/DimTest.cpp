/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationPreset.h"

#include <KLocalizedString>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTest>

using Tool = AnnotationTool::Tool;

class DimTest : public QObject
{
    Q_OBJECT

    static QImage picture(qreal dpr = 1)
    {
        QImage image(QSize(600, 400) * dpr, QImage::Format_RGBA8888_Premultiplied);
        image.fill(Qt::white);
        image.setDevicePixelRatio(dpr);
        return image;
    }

    static void drag(AnnotationDocument &doc, Tool tool, QPointF from, QPointF to)
    {
        doc.tool()->setType(tool);
        doc.tool()->setShadow(false);
        doc.beginItem(from);
        doc.continueItem(to);
        doc.finishItem();
        doc.deselectItem();
    }

    static void addText(AnnotationDocument &doc, Tool tool, QPointF at)
    {
        doc.tool()->setType(tool);
        doc.tool()->setShadow(false);
        doc.beginItem(at);
        doc.finishItem();
        doc.selectedItemWrapper()->setText(QStringLiteral("Hello"));
        doc.selectedItemWrapper()->commitChanges();
    }

    static bool bright(const QImage &image, QPointF at)
    {
        return image.pixelColor((at * image.devicePixelRatio()).toPoint()) == QColor(Qt::white);
    }
    static bool dark(const QImage &image, QPointF at)
    {
        const auto c = image.pixelColor((at * image.devicePixelRatio()).toPoint());
        return c.red() < 80 && c.green() < 80 && c.blue() < 80;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("spectacle");
    }

    void onAndOff()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        const auto original = doc.renderToImage();
        doc.setDimStrength(0.7);
        doc.setDimmed(true);
        // Everything, without any annotation
        auto result = doc.renderToImage();
        for (int y = 0; y < 400; y += 3) {
            for (int x = 0; x < 600; x += 3) {
                QVERIFY(dark(result, QPoint(x, y)));
            }
        }
        doc.setDimStrength(1);
        QCOMPARE(doc.renderToImage().pixelColor(5, 5), QColor(Qt::black));
        doc.setDimStrength(0.7);
        QCOMPARE(doc.renderToImage(), result);
        doc.setDimmed(false);
        QCOMPARE(doc.renderToImage(), original);
        // Off for the next picture
        doc.setDimmed(true);
        doc.clearAnnotations();
        QVERIFY(!doc.isDimmed());
    }

    void reveals_data()
    {
        QTest::addColumn<int>("tool");
        QTest::addColumn<QList<QPointF>>("brightPoints");
        QTest::addColumn<QList<QPointF>>("darkPoints");
        // Everything is dragged from (200,150) to (320,250)
        const QList<QPointF> far{{20, 20}, {580, 380}, {150, 150}, {260, 330}};
        QTest::newRow("rectangle") << int(Tool::RectangleTool) << QList<QPointF>{{210, 160}, {260, 200}, {310, 240}} << far;
        QTest::newRow("ellipse") << int(Tool::EllipseTool) << QList<QPointF>{{260, 200}, {220, 200}} << far + QList<QPointF>{{204, 154}};
        QTest::newRow("dimensions") << int(Tool::DimensionsTool) << QList<QPointF>{{202, 152}, {318, 248}} << far;
        QTest::newRow("arrow") << int(Tool::ArrowTool) << QList<QPointF>{{345, 250}, {320, 275}} << far + QList<QPointF>{{200, 170}, {250, 170}};
        QTest::newRow("line") << int(Tool::LineTool) << QList<QPointF>{{266, 197}, {254, 203}} << far + QList<QPointF>{{300, 170}};
        QTest::newRow("blur") << int(Tool::BlurTool) << QList<QPointF>{} << far + QList<QPointF>{{260, 200}, {205, 155}};
        QTest::newRow("pixelate") << int(Tool::PixelateTool) << QList<QPointF>{} << far + QList<QPointF>{{260, 200}, {205, 155}};
    }
    void reveals()
    {
        QFETCH(int, tool);
        QFETCH(QList<QPointF>, brightPoints);
        QFETCH(QList<QPointF>, darkPoints);
        for (const qreal dpr : {1.0, 1.25, 2.0}) {
            for (const bool dimFirst : {true, false}) {
                AnnotationDocument doc;
                doc.setBaseImage(picture(dpr));
                doc.setDimStrength(0.7);
                doc.setDimmed(dimFirst);
                doc.renderToImage(); // So only what needs to is repainted
                drag(doc, Tool(tool), {200, 150}, {320, 250});
                doc.setDimmed(true);
                const auto result = doc.renderToImage();
                for (const auto &point : brightPoints) {
                    QVERIFY2(bright(result, point), qPrintable(QDebug::toString(point)));
                }
                for (const auto &point : darkPoints) {
                    QVERIFY2(dark(result, point), qPrintable(QDebug::toString(point)));
                }
                doc.undo();
                QVERIFY(dark(doc.renderToImage(), {260, 200}));
                QVERIFY(dark(doc.renderToImage(), {345, 250}));
            }
        }
    }

    // Repainting only the changed parts gives the same as painting everything.
    void partialRepaint()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.setDimmed(true);
        auto check = [&] {
            const auto partial = doc.renderToImage();
            doc.setDimmed(false);
            doc.setDimmed(true);
            const auto full = doc.renderToImage();
            QRect different;
            int largest = 0;
            for (int y = 0; y < full.height(); ++y) {
                for (int x = 0; x < full.width(); ++x) {
                    const auto a = partial.pixelColor(x, y);
                    const auto b = full.pixelColor(x, y);
                    const auto difference = std::max({std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
                    // Smooth edges that cross the repainted region can be rounded differently.
                    if (difference > 1) {
                        different |= QRect(x, y, 1, 1);
                        largest = std::max(largest, difference);
                    }
                }
            }
            QVERIFY2(different.isEmpty(), qPrintable(QDebug::toString(doc.tool()->type()) + QDebug::toString(different) + QString::number(largest) + QStringLiteral(" depth ") + QString::number(doc.undoStackDepth())));
        };
        for (int i = Tool::FreehandTool; i < Tool::NTools; ++i) {
            if (i == Tool::TextTool || i == Tool::CommentTool) {
                addText(doc, Tool(i), {300, 100});
                doc.selectedItemWrapper()->setCalloutTarget({450, 200});
                doc.selectedItemWrapper()->commitChanges();
                check();
                doc.selectedItemWrapper()->transform(-50, 60);
                doc.selectedItemWrapper()->commitChanges();
                doc.deselectItem();
            } else {
                drag(doc, Tool(i), QPointF(30 + i * 20, 200), QPointF(90 + i * 20, 240));
            }
            check();
        }
        while (doc.undoStackDepth() > 0) {
            doc.undo();
            check();
        }
    }

    // Only the text of a comment is bright, not its line or tail, nor what it points at.
    void commentPointer()
    {
        for (int style = 0; style < 3; ++style) {
            AnnotationDocument doc;
            doc.setBaseImage(picture());
            doc.setDimmed(true);
            addText(doc, Tool::CommentTool, {100, 100});
            auto wrapper = doc.selectedItemWrapper();
            wrapper->setFillColor(Qt::black);
            wrapper->setStrokeColor(Qt::black);
            wrapper->setCalloutStyle(style);
            const auto text = wrapper->mousePath().boundingRect();
            wrapper->setCalloutTarget({text.center().x(), 350});
            wrapper->commitChanges();
            const auto result = doc.renderToImage();
            QVERIFY(bright(result, {text.left() - 12, text.center().y()}));
            for (int y = text.bottom() + 30; y < 400; ++y) {
                for (int x = 0; x < 600; ++x) {
                    QVERIFY2(dark(result, QPoint(x, y)), qPrintable(QStringLiteral("style %1 at %2,%3").arg(style).arg(x).arg(y)));
                }
            }
            // It still points there: the tip is black instead of dimmed white.
            QCOMPARE(result.pixelColor(QPointF(text.center().x(), 345).toPoint()), QColor(Qt::black));
        }
    }

    // A loop drawn around something is like a shape, but a wave isn't.
    void freehand()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.setDimmed(true);
        doc.tool()->setType(Tool::FreehandTool);
        doc.tool()->setShadow(false);
        doc.beginItem({350, 200});
        for (int i = 0; i <= 58; ++i) {
            const auto angle = i / 60.0 * 2 * M_PI;
            doc.continueItem({250 + 100 * std::cos(angle), 200 + 100 * std::sin(angle)});
        }
        doc.finishItem();
        doc.deselectItem();
        QVERIFY(bright(doc.renderToImage(), {250, 200}));
        doc.undo();
        doc.beginItem({350, 200});
        for (int i = 0; i <= 30; ++i) {
            const auto angle = i / 60.0 * 2 * M_PI;
            doc.continueItem({250 + 100 * std::cos(angle), 200 + 100 * std::sin(angle)});
        }
        doc.finishItem();
        doc.deselectItem();
        QVERIFY(dark(doc.renderToImage(), {250, 220}));
    }

    // Blur keeps an image of what it covers. It has to be right after dimming is changed.
    void blurWithShape()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        drag(doc, Tool::BlurTool, {100, 100}, {300, 200});
        QVERIFY(bright(doc.renderToImage(), {150, 150}));
        doc.setDimmed(true);
        QVERIFY(dark(doc.renderToImage(), {150, 150}));
        drag(doc, Tool::RectangleTool, {200, 80}, {400, 220});
        QVERIFY(bright(doc.renderToImage(), {250, 150}));
        QVERIFY(dark(doc.renderToImage(), {150, 150}));
        doc.setDimmed(false);
        QVERIFY(bright(doc.renderToImage(), {150, 150}));
    }

    void magnifierAndHighlighter()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.setDimmed(true);
        doc.tool()->setType(Tool::MagnifierTool);
        doc.tool()->setZoom(3);
        doc.tool()->setRoundLens(false);
        drag(doc, Tool::MagnifierTool, {50, 100}, {90, 130});
        doc.selectItem(QRectF(70, 115, 1, 1));
        const auto lens = doc.selectedItemWrapper()->mousePath().boundingRect();
        doc.deselectItem();
        auto result = doc.renderToImage();
        QVERIFY(bright(result, {70, 115}));
        QVERIFY(bright(result, lens.center()));
        QVERIFY(bright(result, lens.topLeft() + QPointF(5, 5)));
        doc.tool()->setType(Tool::HighlighterTool);
        doc.tool()->setStrokeWidth(20);
        doc.tool()->setStrokeColor(Qt::yellow);
        drag(doc, Tool::HighlighterTool, {300, 300}, {500, 300});
        result = doc.renderToImage();
        QCOMPARE(result.pixelColor(350, 300), QColor(Qt::yellow));
        QVERIFY(dark(result, {350, 330}));
        QVERIFY(dark(result, {20, 20}));
    }

    // For only brightening something
    void invisibleRectangle()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.setDimmed(true);
        doc.tool()->setType(Tool::RectangleTool);
        doc.tool()->setStrokeColor(Qt::transparent);
        doc.tool()->setFillColor(Qt::transparent);
        drag(doc, Tool::RectangleTool, {200, 150}, {320, 250});
        const auto result = doc.renderToImage();
        QVERIFY(bright(result, {202, 152}));
        QVERIFY(dark(result, {190, 152}));
        doc.tool()->setStrokeColor(Qt::red);
    }

    void crop()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture(1.25));
        doc.setDimmed(true);
        drag(doc, Tool::RectangleTool, {200, 150}, {320, 250});
        doc.cropCanvas(QRectF(100, 100, 300, 200));
        const auto result = doc.renderToImage();
        QVERIFY(bright(result, {160, 100}));
        QVERIFY(dark(result, {50, 100}));
        QVERIFY(dark(result, {290, 190}));
    }

    void performance()
    {
        AnnotationDocument doc;
        QImage image(3840, 2160, QImage::Format_RGBA8888_Premultiplied);
        image.fill(Qt::white);
        doc.setBaseImage(image);
        doc.setDimmed(true);
        for (int i = 0; i < 20; ++i) {
            drag(doc, i % 2 ? Tool::ArrowTool : Tool::RectangleTool, QPointF(100 + i * 100, 100), QPointF(300 + i * 100, 900));
        }
        QElapsedTimer timer;
        timer.start();
        doc.setDimmed(false);
        doc.renderToImage();
        const auto without = timer.restart();
        doc.setDimmed(true);
        doc.renderToImage();
        const auto with = timer.elapsed();
        qInfo() << "4K:" << without << "ms without," << with << "ms with dimming";
        QVERIFY(with < without + 150);
    }
};

QTEST_MAIN(DimTest)

#include "DimTest.moc"
