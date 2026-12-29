/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationPreset.h"
#include "PresetsDialog.h"

#include <KLocalizedString>
#include <KSharedConfig>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStandardPaths>
#include <QTest>

using Tool = AnnotationTool::Tool;

class PresetsTest : public QObject
{
    Q_OBJECT

    static QImage picture()
    {
        QImage image(500, 400, QImage::Format_RGBA8888_Premultiplied);
        image.fill(Qt::white);
        return image;
    }

    static void addText(AnnotationDocument &doc, QPointF at, const QString &text, Tool type = Tool::TextTool)
    {
        doc.tool()->setType(type);
        doc.beginItem(at);
        doc.finishItem();
        doc.selectedItemWrapper()->setText(text);
        doc.selectedItemWrapper()->commitChanges();
    }

    static void drag(AnnotationDocument &doc, QPointF from, QPointF to)
    {
        doc.beginItem(from);
        doc.continueItem(to);
        doc.finishItem();
        doc.deselectItem();
    }

    static bool select(AnnotationDocument &doc, QPointF at)
    {
        doc.tool()->setType(Tool::SelectTool);
        doc.selectItem(QRectF(at - QPointF(2, 2), QSizeF(4, 4)));
        return doc.selectedItemWrapper()->hasSelection();
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("spectacle");
    }

    void init()
    {
        for (int i = Tool::FreehandTool; i < Tool::NTools; ++i) {
            AnnotationPreset::savePresets(Tool(i), AnnotationPreset::defaultPresetsForType(Tool(i)));
        }
    }

    // What is saved from a tool or an annotation is the same after loading it.
    void saveAndLoad_data()
    {
        QTest::addColumn<int>("type");
        for (int i = Tool::FreehandTool; i < Tool::NTools; ++i) {
            QTest::newRow(QMetaEnum::fromType<Tool>().valueToKey(i)) << i;
        }
    }
    void saveAndLoad()
    {
        QFETCH(int, type);
        const auto defaults = AnnotationPreset::presetsForType(Tool(type));
        QList<AnnotationPreset> saved;
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.tool()->setType(Tool(type));
        doc.tool()->setZoom(5);
        doc.tool()->setRoundLens(false);
        for (const auto &preset : defaults) {
            preset.apply(&doc);
            saved << AnnotationPreset::fromCurrent(&doc, preset.name + QStringLiteral(" ü, [1]=x"));
        }
        if (type == Tool::MagnifierTool) {
            QCOMPARE(saved.constFirst().zoom, 5);
            QCOMPARE(saved.constFirst().roundLens, false);
        }
        AnnotationPreset::savePresets(Tool(type), saved);
        KSharedConfig::openConfig(QStringLiteral("spectaclepresetsrc"), KConfig::SimpleConfig)->reparseConfiguration();
        QCOMPARE(AnnotationPreset::presetsForType(Tool(type)), saved);
        // All can be deleted, without the defaults coming back
        AnnotationPreset::savePresets(Tool(type), {});
        QVERIFY(AnnotationPreset::presetsForType(Tool(type)).isEmpty());
        AnnotationPreset::savePresets(Tool(type), defaults);
        QCOMPARE(AnnotationPreset::presetsForType(Tool(type)), defaults);
    }

    void fromSelection()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.tool()->setType(Tool::EllipseTool);
        const auto presets = AnnotationPreset::presetsForType(Tool::EllipseTool);
        presets[3].apply(&doc);
        drag(doc, {100, 100}, {180, 150});
        presets[0].apply(&doc);
        QVERIFY(select(doc, {140, 125}));
        const auto preset = AnnotationPreset::fromCurrent(&doc);
        QCOMPARE(preset.fillColor, presets[3].fillColor);
        QCOMPARE(preset.shadow, false);
        // Rectangles and ellipses share presets, and so do lines
        AnnotationPreset::savePresets(Tool::RectangleTool, {presets[1]});
        QCOMPARE(AnnotationPreset::presetsForType(Tool::EllipseTool).size(), 1);
        QCOMPARE(AnnotationPreset::presetsForType(Tool::ArrowTool).size(), 5);
    }

    void dialog()
    {
        const auto type = Tool::RectangleTool;
        const auto defaults = AnnotationPreset::presetsForType(type);
        auto current = defaults[2];
        current.strokeWidth = 7;
        auto names = [] {
            QStringList list;
            for (const auto &preset : AnnotationPreset::presetsForType(Tool::RectangleTool)) {
                list << preset.name;
            }
            return list;
        };
        const auto oldNames = names();
        auto click = [](PresetsDialog &dialog, const QString &text) {
            const auto buttons = dialog.findChildren<QPushButton *>();
            for (auto button : buttons) {
                if (button->text().remove(QLatin1Char('&')) == text) {
                    button->click();
                    return;
                }
            }
            QFAIL(qPrintable(text));
        };
        auto change = [&](PresetsDialog &dialog) {
            auto list = dialog.findChild<QListWidget *>();
            list->setCurrentRow(0);
            click(dialog, QStringLiteral("Delete")); // 1 2 3 4
            list->setCurrentRow(0);
            click(dialog, QStringLiteral("Move Down")); // 2 1 3 4
            QCOMPARE(list->currentRow(), 1);
            click(dialog, QStringLiteral("Update to Current Options"));
            list->item(2)->setText(QStringLiteral("  Mine "));
            list->item(3)->setText(QStringLiteral("Mine")); // Used
            list->item(0)->setText(QStringLiteral(" ")); // Not allowed
            click(dialog, QStringLiteral("Add Current Options"));
        };
        {
            PresetsDialog dialog(type, current);
            change(dialog);
            dialog.reject();
            QCOMPARE(names(), oldNames);
        }
        {
            PresetsDialog dialog(type, current);
            dialog.show();
            change(dialog);
            // Typing a name and then OK right away
            auto edit = dialog.findChild<QListWidget *>()->findChild<QLineEdit *>();
            QVERIFY(edit);
            edit->setText(QStringLiteral("Typed"));
            dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        }
        QCOMPARE(names(), QStringList({oldNames[2], oldNames[1], QStringLiteral("Mine"), QStringLiteral("Mine 2"), QStringLiteral("Typed")}));
        const auto presets = AnnotationPreset::presetsForType(type);
        QCOMPARE(presets[1].strokeWidth, 7);
        QCOMPARE(presets[1].strokeColor, current.strokeColor);
        QCOMPARE(presets[4].strokeWidth, 7);
        QCOMPARE(presets[2].fillColor, defaults[3].fillColor);
        {
            PresetsDialog dialog(type, current);
            dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
            dialog.accept();
        }
        QCOMPARE(AnnotationPreset::presetsForType(type), defaults);
    }

    void everyToolHasPresets()
    {
        for (int i = Tool::FreehandTool; i < Tool::NTools; ++i) {
            const auto presets = AnnotationPreset::presetsForType(Tool(i));
            QCOMPARE(presets.size(), i == Tool::TextTool ? 3 : 5);
            QStringList names;
            for (const auto &preset : presets) {
                QVERIFY(!names.contains(preset.name));
                names << preset.name;
            }
        }
        QVERIFY(AnnotationPreset::presetsForType(Tool::SelectTool).isEmpty());
        QVERIFY(AnnotationPreset::presetsForType(Tool::NoTool).isEmpty());
    }

    // Each preset draws something, looks different from the others, and does the same to an
    // existing annotation as to a new one.
    void drawingAndChanging_data()
    {
        QTest::addColumn<int>("type");
        for (int i = Tool::FreehandTool; i < Tool::NTools; ++i) {
            if (i != Tool::TextTool && i != Tool::CommentTool) {
                QTest::newRow(QMetaEnum::fromType<Tool>().valueToKey(i)) << i;
            }
        }
    }
    void drawingAndChanging()
    {
        QFETCH(int, type);
        // Something for blur and highlighter to change, with an edge that the strongest blur keeps
        auto image = picture();
        for (int y = 0; y < 400; ++y) {
            for (int x = 0; x < 500; ++x) {
                if ((x / 5 + y / 5) % 2 || x < 140) {
                    image.setPixelColor(x, y, x < 140 ? QColor(90, 90, 90) : QColor(200, 200, 200));
                }
            }
        }
        const QPointF from(100, 100), to(180, 150);
        const auto presets = AnnotationPreset::presetsForType(Tool(type));
        QList<QImage> results;
        for (const auto &preset : presets) {
            AnnotationDocument doc;
            doc.setBaseImage(image);
            doc.tool()->setType(Tool(type));
            QCOMPARE(AnnotationPreset::currentType(&doc), Tool(type));
            preset.apply(&doc);
            drag(doc, from, to);
            const auto result = doc.renderToImage();
            QVERIFY(result != image.convertToFormat(result.format()));
            QVERIFY(!results.contains(result));
            results << result;
        }
        for (qsizetype i = 0; i < presets.size(); ++i) {
            AnnotationDocument doc;
            doc.setBaseImage(image);
            doc.tool()->setType(Tool(type));
            const auto other = (i + 1) % presets.size();
            presets[other].apply(&doc);
            drag(doc, from, to);
            const auto shownAt = type == Tool::NumberTool ? to : (from + to) / 2;
            QVERIFY(select(doc, shownAt));
            QCOMPARE(AnnotationPreset::presetsForType(AnnotationPreset::currentType(&doc)).constFirst().name, presets.constFirst().name);
            presets[i].apply(&doc);
            doc.deselectItem();
            QCOMPARE(doc.renderToImage(), results[i]);
            // One change to undo
            QCOMPARE(doc.undoStackDepth(), 2);
            doc.undo();
            QCOMPARE(doc.renderToImage(), results[other]);
        }
    }

    void text()
    {
        const auto presets = AnnotationPreset::presetsForType(Tool::TextTool);
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.tool()->setType(Tool::TextTool);
        const QList<std::pair<int, QFontDatabase::SystemFont>> expected{{9, QFontDatabase::FixedFont}, {18, QFontDatabase::GeneralFont}, {11, QFontDatabase::FixedFont}};
        for (int i = 0; i < 3; ++i) {
            presets[i].apply(&doc);
            const auto tool = doc.tool();
            QCOMPARE(tool->font().pixelSize(), expected[i].first);
            QCOMPARE(tool->font().family(), QFontDatabase::systemFont(expected[i].second).family());
            QCOMPARE(tool->hasShadow(), false);
            QCOMPARE(tool->fontColor(), i == 2 ? QColor(51, 255, 51) : QColor(Qt::red));
            QCOMPARE(tool->fillColor().alpha(), i == 2 ? 255 : 0);
            QCOMPARE(tool->strokeColor().alpha(), i == 2 ? 255 : 0);
        }
    }

    void highlighterBackground_data()
    {
        QTest::addColumn<bool>("dark");
        QTest::newRow("light background") << false;
        QTest::newRow("dark background") << true;
    }
    // All colors can be seen on the background and don't hide the text.
    void highlighterBackground()
    {
        QFETCH(bool, dark);
        const QColor background = dark ? Qt::black : Qt::white;
        const QColor text = dark ? Qt::white : Qt::black;
        auto image = picture();
        image.fill(background);
        for (int y = 0; y < 400; ++y) {
            image.setPixelColor(150, y, text);
        }
        auto luma = [](const QColor &c) {
            return c.redF() * 0.299 + c.greenF() * 0.587 + c.blueF() * 0.114;
        };
        auto difference = [](const QColor &a, const QColor &b) {
            return std::max({std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
        };
        const auto presets = AnnotationPreset::presetsForType(Tool::HighlighterTool);
        for (const auto &preset : presets) {
            AnnotationDocument doc;
            doc.setBaseImage(image);
            doc.tool()->setType(Tool::HighlighterTool);
            doc.tool()->setStrokeWidth(20);
            doc.tool()->setDarkBackground(!dark);
            preset.apply(&doc);
            QCOMPARE(doc.tool()->hasDarkBackground(), !dark); // Default presets are only colors
            drag(doc, {100, 100}, {300, 100});
            // Change it afterwards
            QVERIFY(select(doc, {120, 100}));
            doc.selectedItemWrapper()->setDarkBackground(dark);
            doc.selectedItemWrapper()->commitChanges();
            QCOMPARE(AnnotationPreset::fromCurrent(&doc).darkBackground, dark);
            doc.deselectItem();
            const auto result = doc.renderToImage();
            const auto highlighted = result.pixelColor(130, 100);
            QVERIFY(difference(highlighted, background) > 90);
            QCOMPARE(result.pixelColor(150, 100), text);
            QVERIFY(std::abs(luma(highlighted) - luma(text)) > 0.4);
            QCOMPARE(result.pixelColor(130, 200), background);
            doc.undo();
            QVERIFY(difference(doc.renderToImage().pixelColor(130, 100), background) < 10);
        }
        AnnotationDocument doc;
        doc.tool()->setType(Tool::HighlighterTool);
        doc.tool()->setDarkBackground(false);
    }

    void lineStyles_data()
    {
        QTest::addColumn<int>("type");
        for (const auto type : {Tool::FreehandTool, Tool::LineTool, Tool::ArrowTool, Tool::RectangleTool, Tool::EllipseTool, Tool::MagnifierTool, Tool::DimensionsTool}) {
            QTest::newRow(QMetaEnum::fromType<Tool>().valueToKey(type)) << int(type);
        }
    }
    // Dashed and dotted have less color than solid, and can be clicked anywhere on the line.
    void lineStyles()
    {
        QFETCH(int, type);
        QList<int> counts;
        for (const auto style : {Qt::SolidLine, Qt::DashLine, Qt::DotLine}) {
            AnnotationDocument doc;
            doc.setBaseImage(picture());
            doc.tool()->setType(Tool(type));
            AnnotationPreset::presetsForType(Tool(type))[2].apply(&doc);
            doc.tool()->setStrokeWidth(4);
            doc.tool()->setLineStyle(style);
            QCOMPARE(doc.tool()->lineStyle(), int(style));
            drag(doc, {100, 100}, {200, 180});
            const auto result = doc.renderToImage();
            int count = 0;
            for (int y = 0; y < result.height(); ++y) {
                for (int x = 0; x < result.width(); ++x) {
                    count += result.pixelColor(x, y).red() < 100;
                }
            }
            counts << count;
            if (type == Tool::LineTool) {
                for (qreal t = 0; t < 1; t += 0.01) {
                    QVERIFY(doc.itemAt(QRectF(QLineF(100, 100, 200, 180).pointAt(t), QSizeF(0, 0))));
                }
            }
            // The same when changing it afterwards
            QVERIFY(select(doc, {type == Tool::MagnifierTool || type >= Tool::RectangleTool ? QPointF(150, 140) : QPointF(125, 120)}));
            QCOMPARE(doc.selectedItemWrapper()->lineStyle(), int(style));
            doc.selectedItemWrapper()->setLineStyle(Qt::SolidLine);
            doc.selectedItemWrapper()->setLineStyle(style);
            doc.deselectItem();
            QCOMPARE(doc.renderToImage(), result);
            doc.tool()->setType(Tool(type));
            doc.tool()->setLineStyle(Qt::SolidLine);
        }
        QVERIFY2(counts[0] > counts[1] * 1.1, qPrintable(QDebug::toString(counts)));
        QVERIFY2(counts[1] > counts[2], qPrintable(QDebug::toString(counts)));
    }

    // Many tiny dots shouldn't make it slow.
    void dottedPerformance()
    {
        AnnotationDocument doc;
        QImage image(3840, 2160, QImage::Format_RGBA8888_Premultiplied);
        image.fill(Qt::white);
        doc.setBaseImage(image);
        for (const auto type : {Tool::RectangleTool, Tool::EllipseTool, Tool::MagnifierTool, Tool::DimensionsTool}) {
            doc.tool()->setType(type);
            AnnotationPreset::presetsForType(type)[0].apply(&doc);
            doc.tool()->setStrokeWidth(1);
            doc.tool()->setLineStyle(Qt::DotLine);
            doc.beginItem({10, 10});
            QElapsedTimer timer;
            timer.start();
            for (int i = 0; i < 5; ++i) {
                doc.continueItem(type == Tool::MagnifierTool ? QPointF(1000, 600 + i) : QPointF(3800, 2100 + i));
            }
            const auto ms = timer.elapsed() / 5;
            doc.finishItem();
            qInfo() << type << ms << "ms per mouse move";
            QVERIFY(ms < 50);
            doc.deselectItem();
            doc.tool()->setLineStyle(Qt::SolidLine);
        }
    }

    void comment()
    {
        const auto presets = AnnotationPreset::presetsForType(Tool::CommentTool);
        for (const auto &preset : presets) {
            AnnotationDocument doc;
            doc.setBaseImage(picture());
            doc.tool()->setType(Tool::CommentTool);
            preset.apply(&doc);
            addText(doc, {100, 100}, QStringLiteral("Look here"), Tool::CommentTool);
            auto wrapper = doc.selectedItemWrapper();
            QCOMPARE(AnnotationPreset::currentType(&doc), Tool::CommentTool);
            const auto textRect = wrapper->mousePath().boundingRect();
            // The handle starts just below, and there is no arrow yet
            QVERIFY(wrapper->calloutTarget().y() > textRect.bottom());
            QVERIFY(wrapper->calloutTarget().y() < textRect.bottom() + 40);
            const auto before = doc.renderToImage();
            QCOMPARE(before.pixelColor(wrapper->calloutTarget().toPoint()), QColor(Qt::white));

            const QPointF target(300, 250);
            wrapper->setCalloutTarget(target);
            wrapper->commitChanges();
            const auto pointing = doc.renderToImage();
            QVERIFY(pointing.pixelColor(298, 248) != QColor(Qt::white));
            QCOMPARE(pointing.pixelColor(320, 270), QColor(Qt::white));
            QCOMPARE(wrapper->mousePath().boundingRect(), textRect);

            // It still points there after moving the text
            wrapper->transform(-40, 100);
            wrapper->commitChanges();
            QCOMPARE(wrapper->calloutTarget(), target);
            QCOMPARE(wrapper->mousePath().boundingRect(), textRect.translated(-40, 100));
            QVERIFY(doc.renderToImage().pixelColor(297, 249) != QColor(Qt::white));
            QCOMPARE(doc.renderToImage().pixelColor(110, 90), QColor(Qt::white));
            doc.deselectItem();
            QVERIFY(doc.itemAt(QRectF(target - QPointF(3, 1), QSizeF(2, 2))));
            doc.undo();
            QCOMPARE(doc.renderToImage(), pointing);
            doc.undo();
            QCOMPARE(doc.renderToImage(), before);
        }
    }

    void commentStyles()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        doc.tool()->setType(Tool::CommentTool);
        AnnotationPreset::presetsForType(Tool::CommentTool)[0].apply(&doc);
        addText(doc, {100, 100}, QStringLiteral("Look here"), Tool::CommentTool);
        auto wrapper = doc.selectedItemWrapper();
        wrapper->setCalloutTarget({300, 250});
        QList<QImage> images;
        for (int style = 0; style < 3; ++style) {
            wrapper->setCalloutStyle(style);
            images << doc.renderToImage();
            for (int i = 0; i < style; ++i) {
                QVERIFY(images[i] != images[style]);
            }
        }
        // Without outline and background, there's still an arrow in the color of the text
        wrapper->setCalloutStyle(0);
        wrapper->setShadow(false);
        wrapper->setStrokeColor(Qt::transparent);
        wrapper->setFillColor(Qt::transparent);
        wrapper->setFontColor(Qt::blue);
        QCOMPARE(doc.renderToImage().pixelColor(299, 249).blue(), 255);
        QVERIFY(doc.renderToImage().pixelColor(299, 249).red() < 200);
        // Pointing at itself does nothing bad
        wrapper->setCalloutTarget(wrapper->mousePath().boundingRect().center());
        for (int style = 0; style < 3; ++style) {
            wrapper->setCalloutStyle(style);
            QVERIFY(!doc.renderToImage().isNull());
        }
    }

    void terminalBox()
    {
        AnnotationDocument doc;
        doc.setBaseImage(picture());
        const auto presets = AnnotationPreset::presetsForType(Tool::TextTool);
        doc.tool()->setType(Tool::TextTool);
        presets[2].apply(&doc);
        const QImage empty = doc.renderToImage();
        doc.beginItem({100, 100});
        doc.finishItem();
        QCOMPARE(doc.renderToImage(), empty); // Nothing before typing
        doc.selectedItemWrapper()->setText(QStringLiteral("$ ls -la\ntotal 12"));
        doc.selectedItemWrapper()->commitChanges();

        const auto textRect = doc.selectedItemWrapper()->mousePath().boundingRect();
        QCOMPARE(textRect.left(), 100.0); // Without the box, for the text editor
        auto result = doc.renderToImage();
        // Going left from the text: space, a sharp 1px line, and then nothing
        const int y = textRect.center().y();
        int x = 99;
        while (result.pixelColor(x, y) == QColor(Qt::black)) {
            --x;
        }
        QVERIFY(x < 97);
        QCOMPARE(result.pixelColor(x, y), QColor(51, 255, 51));
        QCOMPARE(result.pixelColor(x - 1, y), QColor(Qt::white));

        // Changing to a plain one while editing removes the box, also for the next text
        presets[0].apply(&doc);
        result = doc.renderToImage();
        QCOMPARE(result.pixelColor(97, y), QColor(Qt::white));
        QCOMPARE(doc.tool()->fillColor().alpha(), 0);
        QCOMPARE(doc.selectedItemWrapper()->mousePath().boundingRect().topLeft(), textRect.topLeft());
    }

    void sample()
    {
        const auto path = qEnvironmentVariable("PRESETS_SAMPLE");
        if (path.isEmpty()) {
            QSKIP("Set PRESETS_SAMPLE to a file name to save a picture");
        }
        QImage image(1100, 1050, QImage::Format_RGBA8888_Premultiplied);
        image.fill(QColor(240, 240, 240));
        AnnotationDocument doc;
        doc.setBaseImage(image);
        int row = 0;
        for (int i = Tool::FreehandTool; i < Tool::NTools; ++i, ++row) {
            const auto presets = AnnotationPreset::presetsForType(Tool(i));
            for (qsizetype n = 0; n < presets.size(); ++n) {
                const QPointF at(30 + n * 210, 25 + row * 76);
                doc.tool()->setType(Tool(i));
                presets[n].apply(&doc);
                if (i == Tool::TextTool || i == Tool::CommentTool) {
                    addText(doc, at, QStringLiteral("$ ls -la ~/git"), Tool(i));
                    doc.selectedItemWrapper()->setCalloutTarget(at + QPointF(150, 45));
                    doc.selectedItemWrapper()->commitChanges();
                    doc.deselectItem();
                } else {
                    drag(doc, at, at + (i == Tool::MagnifierTool ? QPointF(20, 14) : QPointF(90, 36)));
                }
            }
        }
        QVERIFY(doc.renderToImage().save(path));
    }
};

QTEST_MAIN(PresetsTest)

#include "PresetsTest.moc"
