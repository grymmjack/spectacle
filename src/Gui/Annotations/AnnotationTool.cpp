/* SPDX-FileCopyrightText: 2022 Marco Martin <mart@kde.org>
 * SPDX-FileCopyrightText: 2022 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationTool.h"
#include "settings.h"

using enum AnnotationTool::Tool;
using enum AnnotationTool::Option;

// clang-format off

// Default value macros

#define DEFAULT_STROKE_WIDTH(ToolName) case ToolName##Tool: { return Settings::default##ToolName##StrokeWidthValue(); }

#define DEFAULT_STROKE_COLOR(ToolName) case ToolName##Tool: { return Settings::default##ToolName##StrokeColorValue(); }

#define DEFAULT_FILL_COLOR(ToolName) case ToolName##Tool: { return Settings::default##ToolName##FillColorValue(); }

#define DEFAULT_FONT(ToolName) case ToolName##Tool: { return Settings::default##ToolName##FontValue(); }

#define DEFAULT_FONT_COLOR(ToolName) case ToolName##Tool: { return Settings::default##ToolName##FontColorValue(); }

#define DEFAULT_SHADOW(ToolName) case ToolName##Tool: { return Settings::default##ToolName##ShadowValue(); }

// No getter macros because there's no way to lowercase the ToolName arg

// Setter macros

#define SET_STROKE_WIDTH(ToolName) case ToolName##Tool: { Settings::set##ToolName##StrokeWidth(width); } break;

#define SET_STROKE_COLOR(ToolName) case ToolName##Tool: { Settings::set##ToolName##StrokeColor(color); } break;

#define SET_FILL_COLOR(ToolName) case ToolName##Tool: { Settings::set##ToolName##FillColor(color); } break;

#define SET_FONT(ToolName) case ToolName##Tool: { Settings::set##ToolName##Font(font); } break;

#define SET_FONT_COLOR(ToolName) case ToolName##Tool: { Settings::set##ToolName##FontColor(color); } break;

#define SET_SHADOW(ToolName) case ToolName##Tool: { Settings::set##ToolName##Shadow(shadow); } break;

// clang-format on

AnnotationTool::AnnotationTool(QObject *parent)
    : QObject(parent)
{
}

AnnotationTool::~AnnotationTool()
{
}

AnnotationTool::Tool AnnotationTool::type() const
{
    return m_type;
}

void AnnotationTool::setType(AnnotationTool::Tool type)
{
    if (m_type == type) {
        return;
    }

    auto oldType = m_type;
    m_type = type;
    Q_EMIT typeChanged();

    auto newOptions = optionsForType(type);
    if (m_options != newOptions) {
        m_options = newOptions;
        Q_EMIT optionsChanged();
    }

    const auto &oldStrokeWidth = strokeWidthForType(oldType);
    const auto &newStrokeWidth = strokeWidthForType(type);
    if (oldStrokeWidth != newStrokeWidth) {
        Q_EMIT strokeWidthChanged(newStrokeWidth);
    }

    const auto &oldStrokeColor = strokeColorForType(oldType);
    const auto &newStrokeColor = strokeColorForType(type);
    if (oldStrokeColor != newStrokeColor) {
        Q_EMIT strokeColorChanged(newStrokeColor);
    }

    const auto &oldFillColor = fillColorForType(oldType);
    const auto &newFillColor = fillColorForType(type);
    if (oldFillColor != newFillColor) {
        Q_EMIT fillColorChanged(newFillColor);
    }

    const auto &oldStrength = strengthForType(oldType);
    const auto &newStrength = strengthForType(type);
    if (oldStrength != newStrength) {
        Q_EMIT strengthChanged(newStrength);
    }

    const auto &oldFont = fontForType(oldType);
    const auto &newFont = fontForType(type);
    if (oldFont != newFont) {
        Q_EMIT fontChanged(newFont);
    }

    const auto &oldFontColor = fontColorForType(oldType);
    const auto &newFontColor = fontColorForType(type);
    if (oldFontColor != newFontColor) {
        Q_EMIT fontColorChanged(newFontColor);
    }

    if (lineStyleForType(oldType) != lineStyleForType(type)) {
        Q_EMIT lineStyleChanged();
    }

    const auto &oldShadow = typeHasShadow(oldType);
    const auto &newShadow = typeHasShadow(type);
    if (oldShadow != newShadow) {
        Q_EMIT shadowChanged(newShadow);
    }
}

void AnnotationTool::resetType()
{
    setType(AnnotationTool::NoTool);
}

bool AnnotationTool::isNoTool() const
{
    return m_type == NoTool;
}

bool AnnotationTool::isMetaTool() const
{
    return m_type > NoTool && m_type < FreehandTool;
}

bool AnnotationTool::isCreationTool() const
{
    return m_type > SelectTool && m_type < NTools;
}

AnnotationTool::Options AnnotationTool::options() const
{
    return m_options;
}

constexpr AnnotationTool::Options AnnotationTool::optionsForType(AnnotationTool::Tool type)
{
    switch (type) {
    case HighlighterTool:
        return {StrokeOption, HighlightOption};
    case FreehandTool:
    case LineTool:
    case ArrowTool:
        return {StrokeOption, ShadowOption, LineStyleOption};
    case RectangleTool:
    case EllipseTool:
        return {StrokeOption, ShadowOption, FillOption, LineStyleOption};
    case BlurTool:
        return {StrengthOption};
    case PixelateTool:
        return {StrengthOption};
    case TextTool:
        return {StrokeOption, FillOption, FontOption, TextOption, ShadowOption, LineStyleOption};
    case CommentTool:
        return {StrokeOption, FillOption, FontOption, TextOption, ShadowOption, LineStyleOption, CalloutOption};
    case NumberTool:
        return {FillOption, ShadowOption, FontOption, NumberOption};
    case MagnifierTool:
        return {StrokeOption, ShadowOption, MagnifierOption, LineStyleOption};
    case DimensionsTool:
        return {StrokeOption, ShadowOption, LineStyleOption};
    default:
        return NoOptions;
    }
}

int AnnotationTool::strokeWidth() const
{
    return strokeWidthForType(m_type);
}

constexpr int AnnotationTool::defaultStrokeWidthForType(AnnotationTool::Tool type)
{
    switch (type) {
        DEFAULT_STROKE_WIDTH(Freehand)
        DEFAULT_STROKE_WIDTH(Highlighter)
        DEFAULT_STROKE_WIDTH(Line)
        DEFAULT_STROKE_WIDTH(Arrow)
        DEFAULT_STROKE_WIDTH(Rectangle)
        DEFAULT_STROKE_WIDTH(Ellipse)
        DEFAULT_STROKE_WIDTH(Magnifier)
        DEFAULT_STROKE_WIDTH(Dimensions)
        DEFAULT_STROKE_WIDTH(Text)
        DEFAULT_STROKE_WIDTH(Comment)
    default:
        return 0;
    }
}

int AnnotationTool::strokeWidthForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case FreehandTool:
        return Settings::freehandStrokeWidth();
    case HighlighterTool:
        return Settings::highlighterStrokeWidth();
    case LineTool:
        return Settings::lineStrokeWidth();
    case ArrowTool:
        return Settings::arrowStrokeWidth();
    case RectangleTool:
        return Settings::rectangleStrokeWidth();
    case EllipseTool:
        return Settings::ellipseStrokeWidth();
    case MagnifierTool:
        return Settings::magnifierStrokeWidth();
    case DimensionsTool:
        return Settings::dimensionsStrokeWidth();
    case TextTool:
        return Settings::textStrokeWidth();
    case CommentTool:
        return Settings::commentStrokeWidth();
    default:
        return 0;
    }
}

void AnnotationTool::setStrokeWidth(int width)
{
    if (!m_options.testFlag(Option::StrokeOption) || strokeWidth() == width) {
        return;
    }

    setStrokeWidthForType(width, m_type);
    Q_EMIT strokeWidthChanged(width);
}

void AnnotationTool::setStrokeWidthForType(int width, AnnotationTool::Tool type)
{
    switch (type) {
        SET_STROKE_WIDTH(Freehand)
        SET_STROKE_WIDTH(Highlighter)
        SET_STROKE_WIDTH(Line)
        SET_STROKE_WIDTH(Arrow)
        SET_STROKE_WIDTH(Rectangle)
        SET_STROKE_WIDTH(Ellipse)
        SET_STROKE_WIDTH(Magnifier)
        SET_STROKE_WIDTH(Dimensions)
        SET_STROKE_WIDTH(Text)
        SET_STROKE_WIDTH(Comment)
    default:
        break;
    }
}

void AnnotationTool::resetStrokeWidth()
{
    setStrokeWidth(defaultStrokeWidthForType(m_type));
}

QColor AnnotationTool::strokeColor() const
{
    return strokeColorForType(m_type);
}

constexpr QColor AnnotationTool::defaultStrokeColorForType(AnnotationTool::Tool type)
{
    switch (type) {
        DEFAULT_STROKE_COLOR(Freehand)
        DEFAULT_STROKE_COLOR(Highlighter)
        DEFAULT_STROKE_COLOR(Line)
        DEFAULT_STROKE_COLOR(Arrow)
        DEFAULT_STROKE_COLOR(Rectangle)
        DEFAULT_STROKE_COLOR(Ellipse)
        DEFAULT_STROKE_COLOR(Magnifier)
        DEFAULT_STROKE_COLOR(Dimensions)
        DEFAULT_STROKE_COLOR(Text)
        DEFAULT_STROKE_COLOR(Comment)
    default:
        return Qt::transparent;
    }
}

QColor AnnotationTool::strokeColorForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case FreehandTool:
        return Settings::freehandStrokeColor();
    case HighlighterTool:
        return Settings::highlighterStrokeColor();
    case LineTool:
        return Settings::lineStrokeColor();
    case ArrowTool:
        return Settings::arrowStrokeColor();
    case RectangleTool:
        return Settings::rectangleStrokeColor();
    case EllipseTool:
        return Settings::ellipseStrokeColor();
    case MagnifierTool:
        return Settings::magnifierStrokeColor();
    case DimensionsTool:
        return Settings::dimensionsStrokeColor();
    case TextTool:
        return Settings::textStrokeColor();
    case CommentTool:
        return Settings::commentStrokeColor();
    default:
        return Qt::transparent;
    }
}

void AnnotationTool::setStrokeColor(const QColor &color)
{
    if (!m_options.testFlag(Option::StrokeOption) || strokeColor() == color) {
        return;
    }

    setStrokeColorForType(color, m_type);
    Q_EMIT strokeColorChanged(color);
}

void AnnotationTool::setStrokeColorForType(const QColor &color, AnnotationTool::Tool type)
{
    switch (type) {
        SET_STROKE_COLOR(Freehand)
        SET_STROKE_COLOR(Highlighter)
        SET_STROKE_COLOR(Line)
        SET_STROKE_COLOR(Arrow)
        SET_STROKE_COLOR(Rectangle)
        SET_STROKE_COLOR(Ellipse)
        SET_STROKE_COLOR(Magnifier)
        SET_STROKE_COLOR(Dimensions)
        SET_STROKE_COLOR(Text)
        SET_STROKE_COLOR(Comment)
    default:
        break;
    }
}

void AnnotationTool::resetStrokeColor()
{
    setStrokeColor(defaultStrokeColorForType(m_type));
}

QColor AnnotationTool::fillColor() const
{
    return fillColorForType(m_type);
}

constexpr QColor AnnotationTool::defaultFillColorForType(AnnotationTool::Tool type)
{
    switch (type) {
        DEFAULT_FILL_COLOR(Rectangle)
        DEFAULT_FILL_COLOR(Ellipse)
        DEFAULT_FILL_COLOR(Number)
        DEFAULT_FILL_COLOR(Text)
        DEFAULT_FILL_COLOR(Comment)
    default:
        return Qt::transparent;
    }
}

QColor AnnotationTool::fillColorForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case RectangleTool:
        return Settings::rectangleFillColor();
    case EllipseTool:
        return Settings::ellipseFillColor();
    case NumberTool:
        return Settings::numberFillColor();
    case TextTool:
        return Settings::textFillColor();
    case CommentTool:
        return Settings::commentFillColor();
    default:
        return Qt::transparent;
    }
}

void AnnotationTool::setFillColor(const QColor &color)
{
    if (!m_options.testFlag(Option::FillOption) || fillColor() == color) {
        return;
    }

    setFillColorForType(color, m_type);
    Q_EMIT fillColorChanged(color);
}

void AnnotationTool::setFillColorForType(const QColor &color, AnnotationTool::Tool type)
{
    switch (type) {
        SET_FILL_COLOR(Rectangle)
        SET_FILL_COLOR(Ellipse)
        SET_FILL_COLOR(Number)
        SET_FILL_COLOR(Text)
        SET_FILL_COLOR(Comment)
    default:
        break;
    }
}

void AnnotationTool::resetFillColor()
{
    setFillColor(defaultFillColorForType(m_type));
}

qreal AnnotationTool::strength() const
{
    return strengthForType(m_type);
}

constexpr qreal AnnotationTool::defaultStrengthForType(AnnotationTool::Tool type)
{
    switch (type) {
    case BlurTool:
        return Settings::defaultBlurStrengthValue();
    case PixelateTool:
        return Settings::defaultPixelateStrengthValue();
    default:
        return 0;
    }
}

qreal AnnotationTool::strengthForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case BlurTool:
        return Settings::blurStrength();
    case PixelateTool:
        return Settings::pixelateStrength();
    default:
        return 0;
    }
}

void AnnotationTool::setStrength(qreal strength)
{
    if (!m_options.testFlag(Option::StrengthOption) || this->strength() == strength) {
        return;
    }

    setStrengthForType(strength, m_type);
    Q_EMIT strengthChanged(strength);
}

void AnnotationTool::setStrengthForType(qreal strength, AnnotationTool::Tool type)
{
    switch (type) {
    case BlurTool:
        Settings::setBlurStrength(strength);
        break;
    case PixelateTool:
        Settings::setPixelateStrength(strength);
        break;
    default:
        break;
    }
}

void AnnotationTool::resetStrength()
{
    setStrength(defaultStrengthForType(m_type));
}

QFont AnnotationTool::font() const
{
    return fontForType(m_type);
}

QFont AnnotationTool::fontForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case TextTool:
        return Settings::textFont();
    case CommentTool:
        return Settings::commentFont();
    case NumberTool:
        return Settings::numberFont();
    default:
        return {};
    }
}

void AnnotationTool::setFont(const QFont &font)
{
    if (!m_options.testFlag(Option::FontOption) || this->font() == font) {
        return;
    }

    setFontForType(font, m_type);
    Q_EMIT fontChanged(font);
}

void AnnotationTool::setFontForType(const QFont &font, AnnotationTool::Tool type)
{
    switch (type) {
        SET_FONT(Text)
        SET_FONT(Comment)
        SET_FONT(Number)
    default:
        break;
    }
}

void AnnotationTool::resetFont()
{
    setFont({});
}

QColor AnnotationTool::fontColor() const
{
    return fontColorForType(m_type);
}

constexpr QColor AnnotationTool::defaultFontColorForType(AnnotationTool::Tool type)
{
    switch (type) {
        DEFAULT_FONT_COLOR(Text)
        DEFAULT_FONT_COLOR(Comment)
        DEFAULT_FONT_COLOR(Number)
    default:
        return Qt::transparent;
    }
}

QColor AnnotationTool::fontColorForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case TextTool:
        return Settings::textFontColor();
    case CommentTool:
        return Settings::commentFontColor();
    case NumberTool:
        return Settings::numberFontColor();
    default:
        return Qt::transparent;
    }
}

void AnnotationTool::setFontColor(const QColor &color)
{
    if (!m_options.testFlag(Option::FontOption) || fontColor() == color) {
        return;
    }

    setFontColorForType(color, m_type);
    Q_EMIT fontColorChanged(color);
}

void AnnotationTool::setFontColorForType(const QColor &color, AnnotationTool::Tool type)
{
    switch (type) {
        SET_FONT_COLOR(Text)
        SET_FONT_COLOR(Comment)
        SET_FONT_COLOR(Number)
    default:
        break;
    }
}

void AnnotationTool::resetFontColor()
{
    setFontColor(defaultFontColorForType(m_type));
}

int AnnotationTool::number() const
{
    return m_number;
}

void AnnotationTool::setNumber(int number)
{
    if (m_number == number) {
        return;
    }

    m_number = number;
    Q_EMIT numberChanged(number);
}

void AnnotationTool::resetNumber()
{
    setNumber(1);
}

bool AnnotationTool::typeHasShadow(AnnotationTool::Tool type) const
{
    switch (type) {
    case FreehandTool:
        return Settings::freehandShadow();
    case LineTool:
        return Settings::lineShadow();
    case ArrowTool:
        return Settings::arrowShadow();
    case RectangleTool:
        return Settings::rectangleShadow();
    case EllipseTool:
        return Settings::ellipseShadow();
    case TextTool:
        return Settings::textShadow();
    case CommentTool:
        return Settings::commentShadow();
    case NumberTool:
        return Settings::numberShadow();
    case MagnifierTool:
        return Settings::magnifierShadow();
    case DimensionsTool:
        return Settings::dimensionsShadow();
    default:
        return false;
    }
}

bool AnnotationTool::hasShadow() const
{
    return typeHasShadow(m_type);
}

void AnnotationTool::setTypeHasShadow(AnnotationTool::Tool type, bool shadow)
{
    switch (type) {
        SET_SHADOW(Freehand)
        SET_SHADOW(Line)
        SET_SHADOW(Arrow)
        SET_SHADOW(Rectangle)
        SET_SHADOW(Ellipse)
        SET_SHADOW(Text)
        SET_SHADOW(Comment)
        SET_SHADOW(Number)
        SET_SHADOW(Magnifier)
        SET_SHADOW(Dimensions)
    default:
        break;
    }
}

void AnnotationTool::setShadow(bool shadow)
{
    if (!m_options.testFlag(Option::ShadowOption) || hasShadow() == shadow) {
        return;
    }

    setTypeHasShadow(m_type, shadow);
    Q_EMIT shadowChanged(shadow);
}

void AnnotationTool::resetShadow()
{
    setShadow(true);
}

bool AnnotationTool::hasPixelSize(const QFont &font)
{
    return font.pixelSize() > 0;
}

int AnnotationTool::zoom() const
{
    return Settings::magnifierZoom();
}

void AnnotationTool::setZoom(int zoom)
{
    if (!m_options.testFlag(Option::MagnifierOption) || this->zoom() == zoom) {
        return;
    }

    Settings::setMagnifierZoom(zoom);
    Q_EMIT zoomChanged();
}

bool AnnotationTool::hasRoundLens() const
{
    return Settings::magnifierRound();
}

void AnnotationTool::setRoundLens(bool round)
{
    if (!m_options.testFlag(Option::MagnifierOption) || hasRoundLens() == round) {
        return;
    }

    Settings::setMagnifierRound(round);
    Q_EMIT roundLensChanged();
}

bool AnnotationTool::hasDarkBackground() const
{
    return Settings::highlighterDarkBackground();
}

void AnnotationTool::setDarkBackground(bool dark)
{
    if (!m_options.testFlag(Option::HighlightOption) || hasDarkBackground() == dark) {
        return;
    }

    Settings::setHighlighterDarkBackground(dark);
    Q_EMIT darkBackgroundChanged();
}

int AnnotationTool::lineStyleForType(AnnotationTool::Tool type) const
{
    switch (type) {
    case FreehandTool:
        return Settings::freehandLineStyle();
    case LineTool:
        return Settings::lineLineStyle();
    case ArrowTool:
        return Settings::arrowLineStyle();
    case RectangleTool:
        return Settings::rectangleLineStyle();
    case EllipseTool:
        return Settings::ellipseLineStyle();
    case TextTool:
        return Settings::textLineStyle();
    case MagnifierTool:
        return Settings::magnifierLineStyle();
    case DimensionsTool:
        return Settings::dimensionsLineStyle();
    case CommentTool:
        return Settings::commentLineStyle();
    default:
        return Qt::SolidLine;
    }
}

int AnnotationTool::lineStyle() const
{
    return lineStyleForType(m_type);
}

void AnnotationTool::setLineStyle(int style)
{
    if (!m_options.testFlag(Option::LineStyleOption) || lineStyle() == style || style < Qt::SolidLine || style > Qt::DotLine) {
        return;
    }

    switch (m_type) {
    case FreehandTool:
        Settings::setFreehandLineStyle(style);
        break;
    case LineTool:
        Settings::setLineLineStyle(style);
        break;
    case ArrowTool:
        Settings::setArrowLineStyle(style);
        break;
    case RectangleTool:
        Settings::setRectangleLineStyle(style);
        break;
    case EllipseTool:
        Settings::setEllipseLineStyle(style);
        break;
    case TextTool:
        Settings::setTextLineStyle(style);
        break;
    case MagnifierTool:
        Settings::setMagnifierLineStyle(style);
        break;
    case DimensionsTool:
        Settings::setDimensionsLineStyle(style);
        break;
    case CommentTool:
        Settings::setCommentLineStyle(style);
        break;
    default:
        break;
    }
    Q_EMIT lineStyleChanged();
}

int AnnotationTool::calloutStyle() const
{
    return Settings::commentStyle();
}

void AnnotationTool::setCalloutStyle(int style)
{
    if (!m_options.testFlag(Option::CalloutOption) || calloutStyle() == style || style < 0 || style > 2) {
        return;
    }

    Settings::setCommentStyle(style);
    Q_EMIT calloutStyleChanged();
}

#include <moc_AnnotationTool.cpp>
