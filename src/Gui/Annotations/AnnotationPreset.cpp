/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationPreset.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QFontDatabase>
#include <QMetaEnum>
#include <QPainter>

using enum AnnotationTool::Tool;

static constexpr QColor red{255, 0, 0};
static constexpr QColor blue{0, 110, 255};
static constexpr QColor green{0, 200, 0};
static constexpr QColor yellow{255, 220, 0};
static constexpr QColor black{0, 0, 0};
static constexpr QColor white{255, 255, 255};
static constexpr QColor none{0, 0, 0, 0};

static QFont systemFont(QFontDatabase::SystemFont type, int pixelSize)
{
    auto font = QFontDatabase::systemFont(type);
    font.setPixelSize(pixelSize);
    return font;
}

static QList<AnnotationPreset> textPresets()
{
    static constexpr QColor terminalGreen{51, 255, 51};
    const auto mono = QFontDatabase::FixedFont;
    const auto sans = QFontDatabase::GeneralFont;
    return {
        {.name = i18nc("@action:inmenu text preset", "Small Red Monospace, 9px"),
         .strokeColor = none,
         .fillColor = none,
         .font = systemFont(mono, 9),
         .fontColor = red,
         .shadow = false,
         .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu text preset", "Red Sans-Serif, 18px"),
         .strokeColor = none,
         .fillColor = none,
         .font = systemFont(sans, 18),
         .fontColor = red,
         .shadow = false,
         .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu text preset", "Terminal, 11px"),
         .strokeWidth = 1,
         .strokeColor = terminalGreen,
         .fillColor = black,
         .font = systemFont(mono, 11),
         .fontColor = terminalGreen,
         .shadow = false,
         .lineStyle = Qt::SolidLine},
    };
}

static QList<AnnotationPreset> commentPresets()
{
    static constexpr QColor terminalGreen{51, 255, 51};
    const auto sans = systemFont(QFontDatabase::GeneralFont, 14);
    return {
        {.name = i18nc("@action:inmenu comment preset", "Red Outline, Arrow"),
         .strokeWidth = 2,
         .strokeColor = red,
         .fillColor = white,
         .font = sans,
         .fontColor = black,
         .shadow = true,
         .lineStyle = Qt::SolidLine,
         .calloutStyle = Traits::Callout::Arrow},
        {.name = i18nc("@action:inmenu comment preset", "Yellow Note, Arrow"),
         .strokeWidth = 2,
         .strokeColor = QColor(205, 150, 0),
         .fillColor = QColor(255, 240, 150),
         .font = sans,
         .fontColor = black,
         .shadow = true,
         .lineStyle = Qt::SolidLine,
         .calloutStyle = Traits::Callout::Arrow},
        {.name = i18nc("@action:inmenu comment preset", "Dark Speech Bubble"),
         .strokeColor = none,
         .fillColor = QColor(45, 45, 45),
         .font = sans,
         .fontColor = white,
         .shadow = true,
         .lineStyle = Qt::SolidLine,
         .calloutStyle = Traits::Callout::Bubble},
        {.name = i18nc("@action:inmenu comment preset", "Blue Dashes, Dot"),
         .strokeWidth = 2,
         .strokeColor = blue,
         .fillColor = white,
         .font = sans,
         .fontColor = black,
         .shadow = false,
         .lineStyle = Qt::DashLine,
         .calloutStyle = Traits::Callout::Dot},
        {.name = i18nc("@action:inmenu comment preset", "Terminal, Arrow"),
         .strokeWidth = 1,
         .strokeColor = terminalGreen,
         .fillColor = black,
         .font = systemFont(QFontDatabase::FixedFont, 11),
         .fontColor = terminalGreen,
         .shadow = false,
         .lineStyle = Qt::SolidLine,
         .calloutStyle = Traits::Callout::Arrow},
    };
}

// For tools that are only a line, so they'd be invisible without it.
static QList<AnnotationPreset> linePresets(int width)
{
    return {
        {.name = i18nc("@action:inmenu preset", "Red with Shadow"), .strokeWidth = width, .strokeColor = red, .shadow = true, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Blue with Shadow"), .strokeWidth = width, .strokeColor = blue, .shadow = true, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Green"), .strokeWidth = width, .strokeColor = green, .shadow = false, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Yellow"), .strokeWidth = width, .strokeColor = yellow, .shadow = false, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Black"), .strokeWidth = width, .strokeColor = black, .shadow = false, .lineStyle = Qt::SolidLine},
    };
}

static QList<AnnotationPreset> shapePresets()
{
    return {
        {.name = i18nc("@action:inmenu preset", "Red Outline with Shadow"), .strokeWidth = 3, .strokeColor = red, .fillColor = none, .shadow = true, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Blue Outline with Shadow"), .strokeWidth = 3, .strokeColor = blue, .fillColor = none, .shadow = true, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Green Outline"), .strokeWidth = 3, .strokeColor = green, .fillColor = none, .shadow = false, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Translucent Yellow Fill"), .strokeColor = none, .fillColor = QColor(255, 220, 0, 90), .shadow = false, .lineStyle = Qt::SolidLine},
        {.name = i18nc("@action:inmenu preset", "Black Fill"), .strokeColor = none, .fillColor = black, .shadow = false, .lineStyle = Qt::SolidLine},
    };
}

static QList<AnnotationPreset> numberPresets()
{
    return {
        {.name = i18nc("@action:inmenu preset", "White on Red with Shadow"), .fillColor = red, .fontColor = white, .shadow = true},
        {.name = i18nc("@action:inmenu preset", "White on Blue with Shadow"), .fillColor = blue, .fontColor = white, .shadow = true},
        {.name = i18nc("@action:inmenu preset", "Black on Green"), .fillColor = green, .fontColor = black, .shadow = false},
        {.name = i18nc("@action:inmenu preset", "Black on Yellow"), .fillColor = yellow, .fontColor = black, .shadow = false},
        {.name = i18nc("@action:inmenu preset", "Red Number Only"), .fillColor = none, .fontColor = red, .shadow = false},
    };
}

static QList<AnnotationPreset> highlighterPresets()
{
    return {
        {.name = i18nc("@action:inmenu preset", "Yellow"), .strokeColor = QColor(255, 255, 0)},
        {.name = i18nc("@action:inmenu preset", "Green"), .strokeColor = QColor(130, 255, 130)},
        {.name = i18nc("@action:inmenu preset", "Pink"), .strokeColor = QColor(255, 150, 210)},
        {.name = i18nc("@action:inmenu preset", "Blue"), .strokeColor = QColor(130, 210, 255)},
        {.name = i18nc("@action:inmenu preset", "Orange"), .strokeColor = QColor(255, 190, 90)},
    };
}

static QList<AnnotationPreset> strengthPresets()
{
    QList<AnnotationPreset> list;
    for (const int percent : {10, 25, 50, 75, 100}) {
        list.append({.name = i18nc("@action:inmenu strength of blur or pixelate", "%1% Strength", percent), .strength = percent / 100.0});
    }
    return list;
}

QList<AnnotationPreset> AnnotationPreset::defaultPresetsForType(AnnotationTool::Tool type)
{
    switch (type) {
    case TextTool:
        return textPresets();
    case CommentTool:
        return commentPresets();
    case FreehandTool:
    case LineTool:
    case ArrowTool:
        return linePresets(4);
    case DimensionsTool:
        return linePresets(2);
    case MagnifierTool: {
        // It can still be seen without a line
        auto list = linePresets(3);
        list.last() = {.name = i18nc("@action:inmenu preset", "No Outline"), .strokeColor = none, .shadow = false, .lineStyle = Qt::SolidLine};
        return list;
    }
    case RectangleTool:
    case EllipseTool:
        return shapePresets();
    case NumberTool:
        return numberPresets();
    case HighlighterTool:
        return highlighterPresets();
    case BlurTool:
    case PixelateTool:
        return strengthPresets();
    default:
        return {};
    }
}

// Presets are saved in groups like [Shapes][2], in the order of the menu.
static KConfigGroup configGroup(AnnotationTool::Tool type)
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("spectaclepresetsrc"), KConfig::SimpleConfig);
    switch (type) {
    // A selected annotation doesn't know which of these it was made with.
    case FreehandTool:
    case LineTool:
    case ArrowTool:
        return config->group(QStringLiteral("Lines"));
    case RectangleTool:
    case EllipseTool:
        return config->group(QStringLiteral("Shapes"));
    default:
        return config->group(QString::fromLatin1(QMetaEnum::fromType<AnnotationTool::Tool>().valueToKey(type)));
    }
}

static constexpr auto countKey = "Count";

// Calls function(key, option) for each option
template<typename Preset, typename Function>
static void forEachOption(Preset &preset, Function function)
{
    function("StrokeWidth", preset.strokeWidth);
    function("StrokeColor", preset.strokeColor);
    function("FillColor", preset.fillColor);
    function("Font", preset.font);
    function("FontColor", preset.fontColor);
    function("Strength", preset.strength);
    function("Shadow", preset.shadow);
    function("Zoom", preset.zoom);
    function("RoundLens", preset.roundLens);
    function("DarkBackground", preset.darkBackground);
    function("LineStyle", preset.lineStyle);
    function("CalloutStyle", preset.calloutStyle);
}

QList<AnnotationPreset> AnnotationPreset::presetsForType(AnnotationTool::Tool type)
{
    const auto defaults = defaultPresetsForType(type);
    if (defaults.isEmpty()) {
        return {};
    }
    const auto group = configGroup(type);
    if (!group.hasKey(countKey)) {
        return defaults;
    }
    QList<AnnotationPreset> presets;
    // The file could be damaged or edited, so don't trust the count.
    const auto count = std::clamp(group.readEntry(countKey, 0), 0, 1000);
    for (int i = 0; i < count; ++i) {
        const auto entry = group.group(QString::number(i));
        AnnotationPreset preset{.name = entry.readEntry("Name", QString())};
        if (preset.name.isEmpty()) {
            continue;
        }
        forEachOption(preset, [&entry]<typename T>(const char *key, std::optional<T> &option) {
            if (entry.hasKey(key)) {
                option = entry.readEntry(key, T{});
            }
        });
        presets.append(preset);
    }
    return presets;
}

void AnnotationPreset::savePresets(AnnotationTool::Tool type, const QList<AnnotationPreset> &presets)
{
    const auto defaults = defaultPresetsForType(type);
    if (defaults.isEmpty()) {
        return;
    }
    auto group = configGroup(type);
    group.deleteGroup();
    if (presets != defaults) {
        group.writeEntry(countKey, int(presets.size()));
        for (qsizetype i = 0; i < presets.size(); ++i) {
            auto entry = group.group(QString::number(i));
            entry.writeEntry("Name", presets[i].name);
            forEachOption(presets[i], [&entry](const char *key, const auto &option) {
                if (option) {
                    entry.writeEntry(key, *option);
                }
            });
        }
    }
    group.sync();
}

QIcon AnnotationPreset::icon(qreal dpr) const
{
    if (strength) {
        return {};
    }
    QPixmap pixmap(QSize(16, 16) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF rect(2, 2, 11, 11);
    if (shadow.value_or(false)) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawRoundedRect(rect.adjusted(1, 1, 3, 3), 2, 2);
    }
    const auto stroke = strokeColor.value_or(Qt::transparent);
    const auto fill = fillColor.value_or(Qt::transparent);
    p.setPen(stroke.alpha() > 0 ? QPen(stroke, 2) : QPen(Qt::NoPen));
    // Only a line: fill it as well, so the color is easy to see
    p.setBrush(fillColor ? fill : stroke);
    p.drawRoundedRect(rect, 2, 2);
    if (fontColor) {
        auto font = p.font();
        font.setPixelSize(fill.alpha() > 0 ? 9 : 14);
        font.setBold(true);
        p.setFont(font);
        p.setPen(*fontColor);
        p.drawText(rect, Qt::AlignCenter | Qt::TextDontClip, QStringLiteral("A"));
    }
    return pixmap;
}

static bool usesSelection(const AnnotationDocument *document)
{
    const auto type = document->tool()->type();
    const auto wrapper = document->selectedItemWrapper();
    return wrapper->hasSelection() && (type == SelectTool || (document->tool()->options().testFlag(AnnotationTool::TextOption) && wrapper->options().testFlag(AnnotationTool::TextOption)));
}

AnnotationTool::Tool AnnotationPreset::currentType(const AnnotationDocument *document)
{
    return usesSelection(document) ? document->selectedItemWrapper()->toolType() : document->tool()->type();
}

template<typename T>
static void getOptions(AnnotationPreset &preset, const T *source)
{
    using enum AnnotationTool::Option;
    const auto options = source->options();
    if (options.testFlag(StrokeOption)) {
        preset.strokeWidth = source->strokeWidth();
        preset.strokeColor = source->strokeColor();
    }
    if (options.testFlag(FillOption)) {
        preset.fillColor = source->fillColor();
    }
    if (options.testFlag(FontOption)) {
        preset.font = source->font();
        preset.fontColor = source->fontColor();
    }
    if (options.testFlag(StrengthOption)) {
        preset.strength = source->strength();
    }
    if (options.testFlag(ShadowOption)) {
        preset.shadow = source->hasShadow();
    }
    if (options.testFlag(MagnifierOption)) {
        preset.zoom = source->zoom();
        preset.roundLens = source->hasRoundLens();
    }
    if (options.testFlag(HighlightOption)) {
        preset.darkBackground = source->hasDarkBackground();
    }
    if (options.testFlag(LineStyleOption)) {
        preset.lineStyle = source->lineStyle();
    }
    if (options.testFlag(CalloutOption)) {
        preset.calloutStyle = source->calloutStyle();
    }
}

AnnotationPreset AnnotationPreset::fromCurrent(const AnnotationDocument *document, const QString &name)
{
    AnnotationPreset preset{.name = name};
    if (usesSelection(document)) {
        getOptions(preset, document->selectedItemWrapper());
    } else {
        getOptions(preset, document->tool());
    }
    return preset;
}

// The setters ignore options that the tool or annotation doesn't have.
template<typename T>
static void setOptions(const AnnotationPreset &preset, T *target)
{
    if (preset.strokeWidth) {
        target->setStrokeWidth(*preset.strokeWidth);
    }
    if (preset.strokeColor) {
        target->setStrokeColor(*preset.strokeColor);
    }
    if (preset.fillColor) {
        target->setFillColor(*preset.fillColor);
    }
    if (preset.font) {
        target->setFont(*preset.font);
    }
    if (preset.fontColor) {
        target->setFontColor(*preset.fontColor);
    }
    if (preset.strength) {
        target->setStrength(*preset.strength);
    }
    if (preset.shadow) {
        target->setShadow(*preset.shadow);
    }
    if (preset.zoom) {
        target->setZoom(*preset.zoom);
    }
    if (preset.roundLens) {
        target->setRoundLens(*preset.roundLens);
    }
    if (preset.darkBackground) {
        target->setDarkBackground(*preset.darkBackground);
    }
    if (preset.lineStyle) {
        target->setLineStyle(*preset.lineStyle);
    }
    if (preset.calloutStyle) {
        target->setCalloutStyle(*preset.calloutStyle);
    }
}

void AnnotationPreset::apply(AnnotationDocument *document) const
{
    if (usesSelection(document)) {
        setOptions(*this, document->selectedItemWrapper());
        document->selectedItemWrapper()->commitChanges();
    }
    // Does nothing for the select tool, because it has no options.
    setOptions(*this, document->tool());
}
