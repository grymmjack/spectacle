/* SPDX-FileCopyrightText: 2022 Marco Martin <mart@kde.org>
 * SPDX-FileCopyrightText: 2024 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "Traits.h"
#include "Geometry.h"
#include "QtCV.h"
#include "settings.h"
#include <KLocalizedString>
#include <QFontMetricsF>
#include <QLocale>
#include <QUuid>

using namespace Qt::StringLiterals;
using G = ::Geometry;

// Stroke

QPen Traits::Stroke::defaultPen()
{
    return {Qt::NoBrush, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
}

int Traits::Text::textFlags() const
{
    return (index() == Text::String ? Qt::AlignLeft | Qt::AlignTop : Qt::AlignCenter) //
        | Qt::TextDontClip | Qt::TextExpandTabs | Qt::TextIncludeTrailingSpaces;
}

QString Traits::Text::text() const
{
    if (index() == String) {
        return std::get<String>(*this);
    } else if (index() == Number) {
        return QLocale::system().toString(std::get<Number>(*this));
    }
    return {};
}

// ImageEffects

static const auto strengthKey = u"strength"_s;

static QString strengthString(qreal strength)
{
    return QString::number(strength, 'f', std::numeric_limits<qreal>::digits10);
}

static constexpr qreal clampStrength(qreal strength)
{
    if (std::isnan(strength)) {
        return 0.0;
    } else if (std::isinf(strength)) {
        return 1.0;
    }
    return std::clamp(strength, 0.0, 1.0);
}

Traits::ImageEffects::Blur::Blur(qreal strength)
    : m_strength(strength)
{
}

qreal Traits::ImageEffects::Blur::strength() const
{
    return m_strength;
}

void Traits::ImageEffects::Blur::setStrength(qreal strength)
{
    strength = clampStrength(strength);
    if (m_strength == strength) {
        return;
    }
    m_strength = strength;
    m_backingStoreCache = {};
}

QImage Traits::ImageEffects::Blur::image(const std::function<QImage()> &getImage, QRectF rect, qreal dpr) const
{
    if ((m_backingStoreCache.isNull() //
         || m_backingStoreCache.devicePixelRatio() != dpr //
         || m_backingStoreCache.text(strengthKey).toDouble() != m_strength)
        && getImage) {
        m_backingStoreCache = getImage();
        if (m_backingStoreCache.isNull()) {
            return m_backingStoreCache;
        }
        // RGBA is better for use with OpenCV
        m_backingStoreCache.convertTo(QImage::Format_RGBA8888_Premultiplied);
        auto mat = QtCV::qImageToMat(m_backingStoreCache);
        // Below this, the effect is nearly invisible.
        static const qreal min = 0.5;
        // Above this, glitches with color splotches happen.
        static const qreal max = 60;
        // Scales with DPR to keep the effect looking similar for different image DPRs.
        const qreal dynamicMin = 1 * dpr;
        const qreal dynamicMax = 16 * dpr;
        const qreal sigma = std::clamp(m_strength * (dynamicMax - dynamicMin) + dynamicMin, min, max);
        QtCV::stackOrGaussianBlurCompatibility(mat, mat, {}, sigma, sigma);
        m_backingStoreCache.setDevicePixelRatio(dpr);
        m_backingStoreCache.setText(strengthKey, strengthString(m_strength));
    }
    QRect copyRect = G::rectScaled(rect, m_backingStoreCache.devicePixelRatio()).toAlignedRect();
    if (copyRect.size() != m_backingStoreCache.size()) {
        return m_backingStoreCache.copy(copyRect);
    }
    return m_backingStoreCache;
}

Traits::ImageEffects::Pixelate::Pixelate(qreal strength)
    : m_strength(strength)
{
}

qreal Traits::ImageEffects::Pixelate::strength() const
{
    return m_strength;
}

void Traits::ImageEffects::Pixelate::setStrength(qreal strength)
{
    strength = clampStrength(strength);
    if (m_strength == strength) {
        return;
    }
    m_strength = strength;
    m_backingStoreCache = {};
}

QImage Traits::ImageEffects::Pixelate::image(const std::function<QImage()> &getImage, QRectF rect, qreal dpr) const
{
    if ((m_backingStoreCache.isNull() //
         || m_backingStoreCache.devicePixelRatio() != dpr //
         || m_backingStoreCache.text(strengthKey).toDouble() != m_strength)
        && getImage) {
        m_backingStoreCache = getImage();
        if (m_backingStoreCache.isNull()) {
            return m_backingStoreCache;
        }
        // 1x would have no effect and a fractional scale would look bad, so 2x is the minimum.
        static const qreal min = 2;
        // Scales with DPR to keep the effect looking similar for different image DPRs.
        const qreal dynamicMin = min * dpr;
        const qreal dynamicMax = 16 * dpr;
        const auto factor = std::max(std::round(m_strength * (dynamicMax - dynamicMin) + dynamicMin), min);
        auto scaleDown = QTransform::fromScale(1 / factor, 1 / factor);
        auto scaleUp = QTransform::fromScale(factor, factor);
        // Smooth when scaling down to average out the colors.
        m_backingStoreCache = m_backingStoreCache.transformed(scaleDown, Qt::SmoothTransformation);
        m_backingStoreCache = m_backingStoreCache.transformed(scaleUp, Qt::FastTransformation);
        m_backingStoreCache.setDevicePixelRatio(dpr);
        m_backingStoreCache.setText(strengthKey, strengthString(m_strength));
    }
    QRect copyRect = G::rectScaled(rect, m_backingStoreCache.devicePixelRatio()).toAlignedRect();
    if (copyRect.size() != m_backingStoreCache.size()) {
        return m_backingStoreCache.copy(copyRect);
    }
    return m_backingStoreCache;
}

// Functions

Traits::Translation Traits::unTranslateScale(qreal sx, qreal sy, const QPointF &oldPoint)
{
    return {-oldPoint.x() * sx + oldPoint.x(), -oldPoint.y() * sy + oldPoint.y()};
}

Traits::Scale Traits::scaleForSize(const QSizeF &oldSize, const QSizeF &newSize)
{
    // We should never divide by zero and we don't need fractional sizes less than 1.
    auto absWidth = std::abs(oldSize.width());
    auto absHeight = std::abs(oldSize.height());
    auto wSign = std::copysign(1.0, oldSize.width());
    auto hSign = std::copysign(1.0, oldSize.height());
    // Don't allow an absolute size less than 1x1.
    const auto wDivisor = std::max(1.0, absWidth) * wSign;
    const auto hDivisor = std::max(1.0, absHeight) * hSign;
    return {newSize.width() / wDivisor, newSize.height() / hDivisor};
}

QPainterPath Traits::minPath(const QPainterPath &path)
{
    if (path.isEmpty()) {
        auto start = path.elementCount() > 0 ? path.elementAt(0) : QPainterPath::Element{};
        QPainterPath dotPath(start);
        dotPath.lineTo(start.x + 0.0001, start.y);
        return dotPath;
    }
    return path;
}

QPainterPath Traits::arrowHead(const QLineF &mainLine, qreal strokeWidth)
{
    const auto &end = mainLine.p2();
    // This should leave a decently sized gap between the arrow head and shaft
    // and a decently sized length for all stroke widths.
    // Arrow head length will grow with stroke width.
    const qreal length = qMax(8.0, strokeWidth * 3.0);
    const qreal angle = mainLine.angle() + 180;
    auto headLine1 = QLineF::fromPolar(length, angle + 30).translated(end);
    auto headLine2 = QLineF::fromPolar(length, angle - 30).translated(end);
    QPainterPath path(headLine1.p2());
    path.lineTo(end);
    path.lineTo(headLine2.p2());
    return path;
}

QPainterPath Traits::createTextPath(const OptTuple &traits)
{
    auto &geometry = std::get<Geometry::Opt>(traits);
    auto &text = std::get<Text::Opt>(traits);
    if (!geometry) {
        return {};
    }
    if (!text) {
        return geometry->path;
    }
    const auto &start = geometry->path.elementCount() > 0 ? geometry->path.elementAt(0) : QPainterPath::Element{};
    QRectF rect{start, start};
    QFontMetricsF fm(text->font);
    QPainterPath path{start};
    if (text->index() == Text::String) {
        // Same as QPainter's default
        const auto tabStopDistance = qRound(fm.horizontalAdvance(u'x') * 8);
        auto size = fm.size(text->textFlags(), text->text(), tabStopDistance);
        size.rwidth() = std::max(size.width(), fm.height());
        size.rheight() = std::max(size.height(), fm.height());
        // TODO: RTL language reversal
        rect.adjust(0, -fm.height() / 2, size.width(), size.height() - fm.height() / 2);
        path.addRect(rect);
    } else if (text->index() == Text::Number) {
        auto margin = fm.capHeight() * 1.33;
        rect.adjust(-margin, -margin, margin, margin);
        path.addEllipse(rect);
    }
    return path;
}

QPainter::CompositionMode Traits::Highlight::compositionMode() const
{
    return darkBackground ? QPainter::CompositionMode_Screen : QPainter::CompositionMode_Darken;
}

QColor Traits::Highlight::color(const QColor &strokeColor) const
{
    auto color = strokeColor;
    if (darkBackground) {
        color.setAlphaF(color.alphaF() * 0.5);
    }
    return color;
}

// Set the dashes for the pen's line style.
static void setLineStyle(QPainterPathStroker &stroker, const QPen &pen)
{
    // Our own patterns, because Qt's don't consider that round caps make dashes longer.
    // They are in units of the width. Thin lines need more space to look like dots.
    const auto width = std::max(1.0, pen.widthF());
    if (pen.style() == Qt::DotLine) {
        stroker.setDashPattern({0.01, 2 + 1 / width});
    } else if (pen.style() == Qt::DashLine) {
        stroker.setDashPattern({3, 2.5 + 1 / width});
    }
}

static QPainterPath createStroke(const QPainterPath &path, const QPen &pen)
{
    QPainterPathStroker stroker(pen);
    setLineStyle(stroker, pen);
    return stroker.createStroke(path);
}

// An outline around the rect that doesn't cover any of it.
static QPainterPath outsideOutline(const QRectF &rect, const QPen &pen)
{
    const auto width = pen.widthF();
    QPainterPath outline;
    if (pen.style() == Qt::SolidLine) {
        outline.addRect(rect.adjusted(-width, -width, width, width));
        QPainterPath inside;
        inside.addRect(rect);
        return outline - inside;
    }
    outline.addRect(rect.adjusted(-width / 2, -width / 2, width / 2, width / 2));
    return createStroke(outline, pen);
}

static bool isTextString(const Traits::OptTuple &traits)
{
    auto &text = std::get<Traits::Text::Opt>(traits);
    return text && text->index() == Traits::Text::String;
}

// The box around the text of a comment
static QRectF calloutBox(const Traits::OptTuple &traits)
{
    const auto height = QFontMetricsF(std::get<Traits::Text::Opt>(traits)->font).height();
    const auto x = std::ceil(height * 0.5);
    const auto y = std::ceil(height * 0.3);
    return Traits::geometryPathBounds(traits).adjusted(-x, -y, x, y).toAlignedRect();
}

// The background of a comment, larger by the margin
static QPainterPath calloutShape(const Traits::OptTuple &traits, qreal margin)
{
    auto &callout = std::get<Traits::Callout::Opt>(traits);
    const auto box = calloutBox(traits);
    const auto outer = box.adjusted(-margin, -margin, margin, margin);
    const auto radius = std::min(6.0, box.height() / 3) + margin;
    QPainterPath path;
    path.addRoundedRect(outer, radius, radius);
    if (callout->style != Traits::Callout::Bubble || !callout->target || outer.contains(*callout->target)) {
        return path;
    }
    // A triangle from the middle of the box to the target
    const QLineF line(box.center(), *callout->target);
    auto side = line.normalVector();
    side.setLength(std::min({box.height() / 3, box.width() / 3, 12.0}) + margin);
    const QPointF offset(side.dx(), side.dy());
    QPainterPath tail(line.p1() + offset);
    tail.lineTo(line.p2());
    tail.lineTo(line.p1() - offset);
    tail.closeSubpath();
    return (path | tail).simplified();
}

QColor Traits::calloutColor(const OptTuple &traits)
{
    auto &stroke = std::get<Stroke::Opt>(traits);
    if (stroke && stroke->pen.color().alpha() > 0) {
        return stroke->pen.color();
    }
    auto &fill = std::get<Fill::Opt>(traits);
    const auto brush = fill ? std::get_if<Fill::Brush>(&fill.value()) : nullptr;
    if (brush && brush->color().alpha() > 0) {
        return brush->color();
    }
    auto &text = std::get<Text::Opt>(traits);
    return text ? text->brush.color() : QColor{};
}

static QPainterPath calloutPointer(const Traits::OptTuple &traits, Qt::PenStyle style)
{
    auto &callout = std::get<Traits::Callout::Opt>(traits);
    auto &stroke = std::get<Traits::Stroke::Opt>(traits);
    if (!callout || !callout->target || !stroke || Traits::geometryPath(traits).isEmpty()) {
        return {};
    }
    const bool plain = Traits::fillPath(traits) == Traits::geometryPath(traits);
    if (callout->style == Traits::Callout::Bubble && !plain) {
        return {};
    }
    const auto width = stroke->pen.color().alpha() > 0 ? stroke->pen.widthF() : 0;
    const auto box = calloutBox(traits).adjusted(-width, -width, width, width);
    const QLineF full(box.center(), *callout->target);
    const auto edge = std::max(std::abs(full.dx()) / (box.width() / 2), std::abs(full.dy()) / (box.height() / 2));
    if (edge <= 1) {
        // Inside the box
        return {};
    }
    const QLineF line(full.pointAt(1 / edge), full.p2());
    auto pen = stroke->pen;
    pen.setWidthF(std::max(2.0, pen.widthF()));
    pen.setStyle(style);
    QPainterPath path(line.p1());
    path.lineTo(line.p2());
    path = createStroke(path, pen);
    if (callout->style == Traits::Callout::Dot) {
        const auto radius = std::max(4.0, pen.widthF() * 1.75);
        QPainterPath dot;
        dot.addEllipse(line.p2(), radius, radius);
        return path | dot;
    }
    pen.setStyle(Qt::SolidLine);
    return path | createStroke(Traits::arrowHead(line, pen.widthF()), pen);
}

QPainterPath Traits::calloutPointer(const OptTuple &traits)
{
    auto &stroke = std::get<Stroke::Opt>(traits);
    return stroke ? ::calloutPointer(traits, stroke->pen.style()) : QPainterPath{};
}

QPainterPath Traits::fillPath(const OptTuple &traits)
{
    const auto path = geometryPath(traits);
    if (!isTextString(traits) || path.isEmpty()) {
        return path;
    }
    auto &fill = std::get<Fill::Opt>(traits);
    auto &stroke = std::get<Stroke::Opt>(traits);
    const auto brush = fill ? std::get_if<Fill::Brush>(&fill.value()) : nullptr;
    if ((!brush || brush->color().alpha() == 0) && (!stroke || stroke->pen.color().alpha() == 0)) {
        // Don't make plain text larger than it looks.
        return path;
    }
    const auto height = QFontMetricsF(std::get<Text::Opt>(traits)->font).height();
    if (std::get<Callout::Opt>(traits)) {
        return calloutShape(traits, 0);
    }
    const auto x = std::ceil(height * 0.4);
    const auto y = std::ceil(height * 0.2);
    QPainterPath box;
    // Aligned for sharp edges
    box.addRect(path.boundingRect().adjusted(-x, -y, x, y).toAlignedRect());
    return box;
}

QPainterPath Traits::Lens::shape(const QRectF &rect) const
{
    QPainterPath path;
    if (round) {
        path.addEllipse(rect);
    } else {
        path.addRect(rect);
    }
    return path;
}

QRectF Traits::Lens::sourceRect(const QRectF &lensRect) const
{
    QRectF rect{{0, 0}, lensRect.size() / zoom};
    rect.moveCenter(sourceCenter);
    return rect;
}

QRectF Traits::lensSourceRect(const OptTuple &traits)
{
    auto &lens = std::get<Lens::Opt>(traits);
    const auto lensRect = geometryPathBounds(traits);
    return lens && !lensRect.isEmpty() ? lens->sourceRect(lensRect) : QRectF{};
}

QPainterPath Traits::lensConnector(const Lens &lens, const QRectF &lensRect)
{
    const auto sourceRect = lens.sourceRect(lensRect);
    if (lensRect.isEmpty() || sourceRect.isEmpty()) {
        return {};
    }
    const QLineF line{sourceRect.center(), lensRect.center()};
    // Where the line leaves the shape, as a part of the line's length.
    auto edge = [&](const QRectF &rect) {
        const auto x = std::abs(line.dx()) / (rect.width() / 2);
        const auto y = std::abs(line.dy()) / (rect.height() / 2);
        const auto distance = lens.round ? std::hypot(x, y) : std::max(x, y);
        return distance > 0 ? 1 / distance : 1.0;
    };
    const auto start = edge(sourceRect);
    const auto end = 1 - edge(lensRect);
    if (start >= end) {
        return {};
    }
    QPainterPath path{line.pointAt(start)};
    path.lineTo(line.pointAt(end));
    return path;
}

QRectF Traits::Dimensions::snapped(const QRectF &rect) const
{
    const auto r = rect.normalized();
    const auto left = std::round(r.left() * dpr);
    const auto top = std::round(r.top() * dpr);
    const auto width = std::max(1.0, std::round(r.right() * dpr) - left);
    const auto height = std::max(1.0, std::round(r.bottom() * dpr) - top);
    return {left / dpr, top / dpr, width / dpr, height / dpr};
}

QSize Traits::Dimensions::pixelSize(const QRectF &rect) const
{
    return {qRound(rect.width() * dpr), qRound(rect.height() * dpr)};
}

QFont Traits::Dimensions::font(qreal strokeWidth)
{
    QFont font;
    font.setPixelSize(qRound(11 + strokeWidth * 1.5));
    font.setBold(true);
    return font;
}

QColor Traits::Dimensions::textColor(const QColor &background)
{
    const auto luma = background.redF() * 0.299 + background.greenF() * 0.587 + background.blueF() * 0.114;
    return luma > 0.55 ? Qt::black : Qt::white;
}

QList<Traits::Dimensions::Label> Traits::Dimensions::labels(const QRectF &rect, qreal strokeWidth) const
{
    const auto size = pixelSize(rect);
    // Not letting KI18n format the numbers, because it would add thousands separators.
    const auto width = QString::number(size.width());
    const auto height = QString::number(size.height());
    const QFontMetricsF fm(font(strokeWidth));
    const auto gap = strokeWidth + 4;
    auto labelSize = [&](const QString &text) {
        return QSizeF{std::ceil(fm.horizontalAdvance(text) + fm.height() * 0.6), std::ceil(fm.height() * 1.2)};
    };
    // Keep it within the bounds in the direction where it can slide along the box.
    auto clamped = [](qreal pos, qreal length, qreal min, qreal max) {
        return std::round(std::max(min, std::min(pos, max - length)));
    };
    // Above the box, or else below, or else inside.
    auto horizontal = [&](const QString &text) {
        QRectF label{{0, 0}, labelSize(text)};
        label.moveLeft(clamped(rect.center().x() - label.width() / 2, label.width(), bounds.left(), bounds.right()));
        if (rect.top() - gap - label.height() >= bounds.top()) {
            label.moveBottom(rect.top() - gap);
        } else if (rect.bottom() + gap + label.height() <= bounds.bottom()) {
            label.moveTop(rect.bottom() + gap);
        } else {
            label.moveTop(std::max(rect.top(), bounds.top()) + 4);
        }
        return Label{label, text};
    };
    // To the right of the box, or else to the left, or else inside.
    auto vertical = [&](const QString &text) {
        QRectF label{{0, 0}, labelSize(text)};
        label.moveTop(clamped(rect.center().y() - label.height() / 2, label.height(), bounds.top(), bounds.bottom()));
        if (rect.right() + gap + label.width() <= bounds.right()) {
            label.moveLeft(rect.right() + gap);
        } else if (rect.left() - gap - label.width() >= bounds.left()) {
            label.moveRight(rect.left() - gap);
        } else {
            label.moveRight(std::min(rect.right(), bounds.right()) - 4);
        }
        return Label{label, text};
    };
    const auto widthLabel = horizontal(i18nc("@label width or height in pixels", "%1 px", width));
    const auto heightLabel = vertical(i18nc("@label width or height in pixels", "%1 px", height));
    if (widthLabel.rect.adjusted(-2, -2, 2, 2).intersects(heightLabel.rect)) {
        return {horizontal(i18nc("@label width x height in pixels", "%1 × %2 px", width, height))};
    }
    return {widthLabel, heightLabel};
}

QList<Traits::Reveal> Traits::reveals(const OptTuple &traits)
{
    auto &geometry = std::get<Traits::Geometry::Opt>(traits);
    if (!geometry || geometry->path.isEmpty()) {
        return {};
    }
    const auto &path = geometry->path;
    auto &stroke = std::get<Stroke::Opt>(traits);
    const auto strokeWidth = stroke ? stroke->pen.widthF() : 0;
    // The end of an arrow with what it points at
    auto spot = [](const QPointF &point) {
        QPainterPath circle;
        circle.addEllipse(point, 36, 36);
        return Reveal{circle};
    };
    if (std::get<Callout::Opt>(traits)) {
        // Only the text. Brightening the pointer or its target would take the focus away from it.
        QPainterPath box;
        box.addRoundedRect(calloutBox(traits), 6, 6);
        return {{box, 16}};
    }
    if (std::get<Text::Opt>(traits)) {
        return {{fillPath(traits), 16}};
    }
    if (auto &lens = std::get<Lens::Opt>(traits)) {
        return {{path, strokeWidth}, {lens->shape(lensSourceRect(traits)), strokeWidth}};
    }
    if (std::get<Dimensions::Opt>(traits)) {
        return {{path}};
    }
    if (std::get<Arrow::Opt>(traits)) {
        return {spot(path.elementAt(path.elementCount() - 1))};
    }
    if (std::get<Highlight::Opt>(traits)) {
        return {{path, strokeWidth + 4, false}};
    }
    if (auto &fill = std::get<Fill::Opt>(traits)) {
        return fill->index() == Fill::Brush ? QList<Reveal>{{path, strokeWidth}} : QList<Reveal>{};
    }
    // A freehand line around something is meant like a shape.
    const auto rect = path.boundingRect();
    const QPointF start = path.elementAt(0);
    const auto gap = QLineF(start, path.currentPosition()).length();
    const bool closed = std::min(rect.width(), rect.height()) > 20 && gap < std::hypot(rect.width(), rect.height()) / 4;
    return {{path, strokeWidth + 24, closed}};
}

static QPainterPath strokePathForPen(const Traits::OptTuple &traits, const QPen &pen)
{
    using namespace Traits;
    auto &geometry = std::get<Traits::Geometry::Opt>(traits);
    if (!geometry) {
        return {};
    }
    QPainterPathStroker stroker(pen);
    setLineStyle(stroker, pen);
    if (auto &lens = std::get<Lens::Opt>(traits)) {
        const auto lensRect = geometry->path.boundingRect();
        if (lensRect.isEmpty()) {
            return {};
        }
        const auto sourceRect = lens->sourceRect(lensRect);
        if (pen.style() != Qt::SolidLine) {
            // Combining many dashes the way it's done below would be slow, so only leave out those
            // that are behind the lens.
            auto path = stroker.createStroke(geometry->path);
            const auto dashes = stroker.createStroke(lens->shape(sourceRect)).toSubpathPolygons();
            for (const auto &dash : dashes) {
                if (!geometry->path.contains(dash.boundingRect().center())) {
                    path.addPolygon(dash);
                }
            }
            path.addPath(stroker.createStroke(lensConnector(lens.value(), lensRect)));
            path.setFillRule(Qt::WindingFill);
            return path;
        }
        auto source = stroker.createStroke(lens->shape(sourceRect));
        const auto connector = lensConnector(lens.value(), lensRect);
        if (!connector.isEmpty()) {
            source |= stroker.createStroke(connector);
        }
        // The lens is in front of the source if they overlap.
        return (source - geometry->path) | stroker.createStroke(geometry->path);
    }
    if (auto &dimensions = std::get<Dimensions::Opt>(traits)) {
        const auto rect = geometry->path.boundingRect();
        if (rect.isEmpty()) {
            return {};
        }
        const auto width = pen.widthF();
        auto outline = outsideOutline(rect, pen);
        const auto labels = dimensions->labels(rect, width);
        for (const auto &label : labels) {
            QPainterPath background;
            background.addRoundedRect(label.rect, 4, 4);
            if (pen.style() == Qt::SolidLine) {
                outline |= background;
            } else {
                // They don't overlap, and combining many dashes would be slow.
                outline.addPath(background);
            }
        }
        return outline;
    }
    if (isTextString(traits)) {
        // Around the background, so that it's sharp and doesn't get closer to the text when wider.
        const auto inside = fillPath(traits);
        const auto width = pen.color().alpha() > 0 ? pen.widthF() : 0;
        if (width <= 0) {
            return inside;
        }
        if (std::get<Callout::Opt>(traits)) {
            return stroker.createStroke(calloutShape(traits, width / 2));
        }
        return outsideOutline(inside.boundingRect(), pen);
    }
    auto minPath = Traits::minPath(geometry->path); // Will always have at least 2 points.
    if (auto &arrow = std::get<Arrow::Opt>(traits)) {
        const int size = minPath.elementCount();
        const QLineF lastLine{minPath.elementAt(size - 2), minPath.elementAt(size - 1)};
        auto arrowHead = Traits::arrowHead(lastLine, pen.widthF());
        auto solidPen = pen;
        solidPen.setStyle(Qt::SolidLine);
        return stroker.createStroke(minPath) | createStroke(arrowHead, solidPen);
    } else {
        return stroker.createStroke(minPath);
    }
}

QPainterPath Traits::createStrokePath(const OptTuple &traits)
{
    auto &stroke = std::get<Stroke::Opt>(traits);
    return stroke ? strokePathForPen(traits, stroke->pen) : QPainterPath{};
}

QPainterPath Traits::createInteractivePath(const OptTuple &traits)
{
    auto &geometry = std::get<Geometry::Opt>(traits);
    auto &stroke = std::get<Stroke::Opt>(traits);
    QPainterPath mousePath;
    if (geometry && !geometry->path.isEmpty()) {
        mousePath = fillPath(traits);
    }
    // Ensure you can click anywhere within the bounds.
    mousePath.setFillRule(Qt::WindingFill);
    if (stroke && !stroke->path.isEmpty()) {
        if (stroke->pen.style() == Qt::SolidLine) {
            mousePath |= stroke->path;
        } else {
            // You should be able to click between the dashes too.
            auto pen = stroke->pen;
            pen.setStyle(Qt::SolidLine);
            mousePath |= strokePathForPen(traits, pen);
        }
    }
    if (std::get<Callout::Opt>(traits)) {
        mousePath |= ::calloutPointer(traits, Qt::SolidLine);
    }
    if (auto &lens = std::get<Lens::Opt>(traits); lens && !mousePath.isEmpty()) {
        mousePath |= lens->shape(lensSourceRect(traits));
    }

    return mousePath.simplified();
}

QRectF Traits::createVisualRect(const OptTuple &traits)
{
    auto &geometry = std::get<Geometry::Opt>(traits);
    auto &stroke = std::get<Stroke::Opt>(traits);
    if (!geometry) {
        return {};
    }
    QRectF visualRect;
    if (stroke) {
        visualRect = stroke->path.boundingRect() | fillPath(traits).boundingRect();
    } else {
        visualRect = fillPath(traits).boundingRect();
    }
    if (std::get<Callout::Opt>(traits)) {
        visualRect |= calloutPointer(traits).boundingRect();
    }
    // Add Shadow margins if not empty.
    auto &shadow = std::get<Shadow::Opt>(traits);
    if (shadow && shadow->enabled && !visualRect.isEmpty()) {
        visualRect += Shadow::margins;
    }
    return visualRect;
}

void Traits::fastInitOptTuple(OptTuple &traits)
{
    auto &geometry = std::get<Geometry::Opt>(traits);
    if (geometry) {
        // Set Geometry::path from Font and Text/Number if empty.
        auto &text = std::get<Text::Opt>(traits);
        if (geometry->path.isEmpty() && text) {
            geometry->path = Traits::createTextPath(traits);
        }
        // Set Stroke::path from Geometry and Arrow if empty.
        auto &stroke = std::get<Stroke::Opt>(traits);
        if (stroke && stroke->path.isEmpty()) {
            stroke->path = createStrokePath(traits);
        }
        // Set Visual::rect from Stroke and Geometry if empty.
        auto &visual = std::get<Visual::Opt>(traits);
        if (visual && visual->rect.isEmpty()) {
            visual->rect = createVisualRect(traits);
        }
    }
}

void Traits::initOptTuple(OptTuple &traits)
{
    fastInitOptTuple(traits);
    auto &interactive = std::get<Interactive::Opt>(traits);
    if (interactive && interactive->path.isEmpty()) {
        // Set Interactive::path from Stroke and Geometry if empty.
        interactive->path = createInteractivePath(traits);
    }
}

template<typename T>
void clearForInitHelper(Traits::OptTuple &traits)
{
    auto &traitOpt = std::get<std::optional<T>>(traits);
    if (!traitOpt) {
        return;
    }
    auto &trait = traitOpt.value();
    if constexpr (std::same_as<T, Traits::Interactive>) {
        trait.path.clear();
    } else if constexpr (std::same_as<T, Traits::Visual>) {
        trait.rect = {};
    } else if constexpr (std::same_as<T, Traits::Stroke>) {
        trait.path.clear();
    } else if constexpr (std::same_as<T, Traits::Text>) {
        auto &geometry = std::get<Traits::Geometry::Opt>(traits);
        if (!geometry) {
            return;
        }
        if (trait.index() == Traits::Text::String) {
            QFontMetricsF fm(trait.font);
            // TODO: RTL language reversal
            QPointF topLeft;
            if (geometry->path.elementCount() == 1) {
                topLeft = geometry->path.elementAt(0);
            } else {
                topLeft = geometry->path.boundingRect().topLeft();
            }
            geometry->path = QPainterPath{topLeft + QPointF{0, fm.height() / 2}};
        } else if (trait.index() == Traits::Text::Number) {
            QPointF point;
            if (geometry->path.elementCount() == 1) {
                point = geometry->path.elementAt(0);
            } else {
                point = geometry->path.boundingRect().center();
            }
            geometry->path = QPainterPath{point};
        }
    }
}

void Traits::clearForInit(OptTuple &traits)
{
    clearForInitHelper<Interactive>(traits);
    clearForInitHelper<Visual>(traits);
    clearForInitHelper<Stroke>(traits);
    clearForInitHelper<Text>(traits);
}

void Traits::reInitTraits(OptTuple &traits)
{
    clearForInit(traits);
    initOptTuple(traits);
}

void Traits::transformTraits(const QTransform &transform, OptTuple &traits)
{
    if (transform.isIdentity()) {
        return;
    }
    auto &geometry = std::get<Geometry::Opt>(traits);
    if (geometry && std::get<Lens::Opt>(traits)) {
        // Only the lens moves. The source stays, so the rest has to be recreated.
        geometry->path = transform.map(geometry->path);
        reInitTraits(traits);
        return;
    }
    if (geometry && std::get<Callout::Opt>(traits)) {
        // Only the text moves, not what it points at.
        geometry->path.translate(transform.dx(), transform.dy());
        reInitTraits(traits);
        return;
    }
    if (auto &dimensions = std::get<Dimensions::Opt>(traits); geometry && dimensions) {
        // The labels depend on the position, so the rest has to be recreated.
        const auto oldRect = geometry->path.boundingRect();
        auto rect = dimensions->snapped(transform.mapRect(oldRect));
        if (transform.type() == QTransform::TxTranslate) {
            // Rounding each edge could change the size by a pixel.
            rect.setSize(oldRect.size());
        }
        geometry->path.clear();
        geometry->path.addRect(rect);
        reInitTraits(traits);
        return;
    }
    auto &text = std::get<Text::Opt>(traits);
    bool onlyTranslating = transform.type() == QTransform::TxTranslate || text;
    if (geometry && onlyTranslating) {
        geometry->path.translate(transform.dx(), transform.dy());
    } else if (geometry) {
        geometry->path = transform.map(geometry->path);
    }
    auto &interactive = std::get<Interactive::Opt>(traits);
    if (interactive && onlyTranslating) {
        interactive->path.translate(transform.dx(), transform.dy());
    } else if (interactive) {
        interactive->path = transform.map(interactive->path);
    }
    auto &visual = std::get<Visual::Opt>(traits);
    if (visual && onlyTranslating) {
        // This is dependent on other traits, but as long as all traits have,
        // the same transformations, transforming at this time should be fine.
        visual->rect.translate(transform.dx(), transform.dy());
    } else if (geometry) {
        // This is dependent on other traits, but as long as all traits have,
        // the same transformations, transforming at this time should be fine.
        visual->rect = transform.mapRect(visual->rect);
    }
    auto &stroke = std::get<Stroke::Opt>(traits);
    if (stroke && onlyTranslating) {
        // If the stroke already has the arrow in it,
        // we shouldn't need to completely regenerate the stroke with QPainterPathStroker.
        stroke->path.translate(transform.dx(), transform.dy());
    } else if (stroke) {
        stroke->path = transform.map(stroke->path);
    }
}

// Whether the values of the traits without std::optional are considered valid.
template<>
bool Traits::isValidTrait<Traits::Geometry>(const Traits::Geometry &trait)
{
    return !trait.path.isEmpty();
}
template<>
bool Traits::isValidTrait<Traits::Interactive>(const Traits::Interactive &trait)
{
    return !trait.path.isEmpty();
}
template<>
bool Traits::isValidTrait<Traits::Visual>(const Traits::Visual &trait)
{
    return !trait.rect.isEmpty();
}
template<>
bool Traits::isValidTrait<Traits::Stroke>(const Traits::Stroke &trait)
{
    return !trait.path.isEmpty();
}
template<>
bool Traits::isValidTrait<Traits::Fill>(const Traits::Fill &trait)
{
    switch (trait.index()) {
    case Fill::Brush:
        return std::get<Fill::Brush>(trait) != Qt::NoBrush;
    case Fill::Blur:
    case Fill::Pixelate:
        return true;
    default:
        return false;
    }
}
template<>
bool Traits::isValidTrait<Traits::Highlight>(const Traits::Highlight &)
{
    return true;
}
template<>
bool Traits::isValidTrait<Traits::Arrow>(const Traits::Arrow &)
{
    return true;
}
template<>
bool Traits::isValidTrait<Traits::Text>(const Traits::Text &trait)
{
    return trait.brush != Qt::NoBrush //
        && (trait.index() == Traits::Text::Number || !trait.text().isEmpty());
}
template<>
bool Traits::isValidTrait<Traits::Shadow>(const Traits::Shadow &)
{
    return true;
}
template<>
bool Traits::isValidTrait<Traits::Lens>(const Traits::Lens &trait)
{
    return trait.zoom >= 1;
}
template<>
bool Traits::isValidTrait<Traits::Dimensions>(const Traits::Dimensions &trait)
{
    return trait.dpr > 0;
}
template<>
bool Traits::isValidTrait<Traits::Callout>(const Traits::Callout &)
{
    return true;
}
template<>
bool Traits::isValidTrait<Traits::Meta::Delete>(const Traits::Meta::Delete &)
{
    return true;
}
template<>
bool Traits::isValidTrait<Traits::Meta::Crop>(const Traits::Meta::Crop &)
{
    return true;
}

// Whether the std::optionals are considered valid.
template<typename T>
bool Traits::isValidTraitOpt(const Traits::OptTuple &traits, bool isNullValid)
{
    auto &traitOpt = std::get<std::optional<T>>(traits);
    if (!traitOpt) {
        return isNullValid;
    }
    auto &trait = traitOpt.value();

    if constexpr (std::same_as<T, Traits::Geometry>) {
        return Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Traits::Interactive>) {
        return Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Traits::Visual>) {
        return Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Meta::Delete>) {
        return Traits::isValidTrait(trait);
    }

    // Traits that depend on geometry
    auto &geometry = std::get<Traits::Geometry::Opt>(traits);
    const bool validGeometry = geometry && Traits::isValidTrait(geometry.value());
    if constexpr (std::same_as<T, Stroke>) {
        return validGeometry && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Fill>) {
        return validGeometry && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Text>) {
        return validGeometry && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Lens>) {
        return validGeometry && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Callout>) {
        return validGeometry && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Dimensions>) {
        return validGeometry && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Meta::Crop>) {
        return validGeometry && Traits::isValidTrait(trait);
    }

    // Traits that depend on vector graphic traits
    auto &stroke = std::get<Stroke::Opt>(traits);
    auto &fill = std::get<Fill::Opt>(traits);
    auto &text = std::get<Text::Opt>(traits);
    const bool validStroke = stroke && Traits::isValidTrait(stroke.value());
    const bool validFill = fill && Traits::isValidTrait(fill.value());
    const bool validText = text && Traits::isValidTrait(text.value());
    if constexpr (std::same_as<T, Highlight>) {
        return validGeometry && (validStroke || validFill || validText) //
            && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Arrow>) {
        return validGeometry && (validStroke || validFill || validText) //
            && Traits::isValidTrait(trait);
    }
    if constexpr (std::same_as<T, Shadow>) {
        return validGeometry && (validStroke || validFill || validText) //
            && Traits::isValidTrait(trait);
    }
    return false;
}

template<typename... Ts>
bool isValidHelper(const Traits::OptTuple &traits)
{
    return (Traits::isValidTraitOpt<Ts>(traits, true) && ...);
}

bool Traits::isValid(const OptTuple &traits)
{
    return isValidHelper<Geometry, Interactive, Visual, Stroke, Fill, Highlight, Arrow, Text, Shadow, Meta::Delete, Meta::Crop, Lens, Dimensions, Callout>(traits);
}

bool Traits::isVisible(const OptTuple &traits)
{
    // Text that is still empty has nothing to show, not even a background.
    return Traits::isValidTraitOpt<Text>(traits, true) && Traits::isValidTraitOpt<Visual>(traits, false) //
        && Traits::isValidTraitOpt<Geometry>(traits, false) //
        && (Traits::isValidTraitOpt<Stroke>(traits, false) //
            || Traits::isValidTraitOpt<Fill>(traits, false) //
            || Traits::isValidTraitOpt<Text>(traits, false));
}

bool Traits::canBeVisible(const OptTuple &traits)
{
    return std::get<Visual::Opt>(traits) //
        && std::get<Geometry::Opt>(traits) //
        && (std::get<Stroke::Opt>(traits) //
            || std::get<Fill::Opt>(traits) //
            || std::get<Text::Opt>(traits));
}

QPainterPath Traits::geometryPath(const OptTuple &traits)
{
    auto &geometry = std::get<Geometry::Opt>(traits);
    return geometry ? geometry->path : QPainterPath{};
}

QRectF Traits::geometryPathBounds(const OptTuple &traits)
{
    auto &geometry = std::get<Geometry::Opt>(traits);
    return geometry ? geometry->path.boundingRect() : QRectF{};
}

QPainterPath Traits::interactivePath(const OptTuple &traits)
{
    auto &interactive = std::get<Interactive::Opt>(traits);
    return interactive ? interactive->path : QPainterPath{};
}

QRectF Traits::visualRect(const OptTuple &traits)
{
    auto &visual = std::get<Visual::Opt>(traits);
    return visual ? visual->rect : QRectF{};
}

// QDebug operator<< declarations

// Traits

QDebug operator<<(QDebug debug, const Traits::Geometry &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Geometry" << '(';
    debug << (const void *)&trait;
    debug << ",\n    path=" << trait.path;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Interactive &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Interactive" << '(';
    debug << (const void *)&trait;
    debug << ",\n    path=" << trait.path;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Visual &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Visual" << '(';
    debug << (const void *)&trait;
    debug << ",\n    rect=" << trait.rect;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Stroke &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Stroke" << '(';
    debug << (const void *)&trait;
    debug << ",\n    pen=" << trait.pen;
    debug << ",\n    path=" << trait.path;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Fill &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Fill" << '(';
    debug << (const void *)&trait;
    debug << ", ";
    switch (trait.index()) {
    case Fill::Brush:
        debug << std::get<Fill::Brush>(trait);
        break;
    case Fill::Blur:
        debug << std::get<Fill::Blur>(trait);
        break;
    case Fill::Pixelate:
        debug << std::get<Fill::Pixelate>(trait);
        break;
    default:
        break;
    }
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Highlight &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Highlight" << '(';
    debug << (const void *)&trait;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Arrow &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Arrow" << '(';
    debug << (const void *)&trait;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Text &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Text" << '(';
    debug << (const void *)&trait;
    debug << ",\n    text=" << trait.text();
    debug << ",\n    brush=" << trait.brush;
    debug << ",\n    font=" << trait.font;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Shadow &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Shadow" << '(';
    debug << (const void *)&trait;
    debug << ",\n    enabled=" << trait.enabled;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Lens &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Lens" << '(';
    debug << (const void *)&trait;
    debug << ",\n    sourceCenter=" << trait.sourceCenter;
    debug << ",\n    zoom=" << trait.zoom;
    debug << ",\n    round=" << trait.round;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Dimensions &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Dimensions" << '(';
    debug << (const void *)&trait;
    debug << ",\n    dpr=" << trait.dpr;
    debug << ",\n    bounds=" << trait.bounds;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Callout &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Callout" << '(';
    debug << (const void *)&trait;
    debug << ",\n    style=" << int(trait.style);
    debug << ",\n    target=" << trait.target.value_or(QPointF{});
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Meta::Delete &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Delete" << '(';
    debug << (const void *)&trait;
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::Meta::Crop &trait)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Crop" << '(';
    debug << (const void *)&trait;
    debug << ')';
    return debug;
}

// ImageEffects

QDebug operator<<(QDebug debug, const Traits::ImageEffects::Blur &ref)
{
    using namespace Traits::ImageEffects;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Blur" << '(';
    debug << (const void *)&ref;
    debug << ", strength=" << ref.strength();
    debug << ')';
    return debug;
}

QDebug operator<<(QDebug debug, const Traits::ImageEffects::Pixelate &ref)
{
    using namespace Traits::ImageEffects;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "Pixelate" << '(';
    debug << (const void *)&ref;
    debug << ", strength=" << ref.strength();
    debug << ')';
    return debug;
}

// Optionals
// clang-format off
#define OPTIONAL_DEBUG_DEF(ClassName)\
QDebug operator<<(QDebug debug, const Traits::ClassName::Opt &optional)\
{\
    using namespace Traits;\
    QDebugStateSaver stateSaver(debug);\
    debug.nospace();\
    debug << "Opt" << '<';\
    if (optional.has_value()) {\
        debug << optional.value();\
    } else {\
        debug << #ClassName << "(0x0)";\
    }\
    debug << ">(" << &optional << ')';\
    return debug;\
}
// clang-format on
OPTIONAL_DEBUG_DEF(Geometry)
OPTIONAL_DEBUG_DEF(Interactive)
OPTIONAL_DEBUG_DEF(Visual)
OPTIONAL_DEBUG_DEF(Stroke)
OPTIONAL_DEBUG_DEF(Fill)
OPTIONAL_DEBUG_DEF(Highlight)
OPTIONAL_DEBUG_DEF(Arrow)
OPTIONAL_DEBUG_DEF(Text)
OPTIONAL_DEBUG_DEF(Shadow)
OPTIONAL_DEBUG_DEF(Lens)
OPTIONAL_DEBUG_DEF(Dimensions)
OPTIONAL_DEBUG_DEF(Callout)
OPTIONAL_DEBUG_DEF(Meta::Delete)
OPTIONAL_DEBUG_DEF(Meta::Crop)

#undef OPTIONAL_DEBUG_DEF

QDebug operator<<(QDebug debug, const Traits::OptTuple &optTuple)
{
    using namespace Traits;
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "OptTuple" << '(';
    debug << (const void *)&optTuple;
    debug << ",\n  " << std::get<Traits::Geometry::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Interactive::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Visual::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Stroke::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Fill::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Highlight::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Arrow::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Text::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Shadow::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Meta::Delete::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Meta::Crop::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Lens::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Dimensions::Opt>(optTuple);
    debug << ",\n  " << std::get<Traits::Callout::Opt>(optTuple);
    debug << ')';
    return debug;
}
