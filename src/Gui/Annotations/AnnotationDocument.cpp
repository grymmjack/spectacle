/*
 *  SPDX-FileCopyrightText: 2022 Marco Martin <mart@kde.org>
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

#include "AnnotationDocument.h"
#include "settings.h"
#include "EffectUtils.h"
#include "Geometry.h"
#include "DebugUtils.h"
#include "ImageMetaData.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QtMath>
#include <memory>
#include <source_location>

using G = Geometry;

QImage defaultImage(const QSize &size, qreal dpr)
{
    // RGBA is better for use with OpenCV
    QImage image(size, QImage::Format_RGBA8888_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    return image;
}

inline QRectF deviceIndependentRect(const QImage &image)
{
    return {{0, 0}, image.deviceIndependentSize()};
}

AnnotationDocument::AnnotationDocument(QObject *parent)
    : QObject(parent)
    , m_tool(new AnnotationTool(this))
    , m_selectedItemWrapper(new SelectedItemWrapper(this))
{
}

AnnotationDocument::~AnnotationDocument()
{
}

AnnotationTool *AnnotationDocument::tool() const
{
    return m_tool;
}

SelectedItemWrapper *AnnotationDocument::selectedItemWrapper() const
{
    return m_selectedItemWrapper;
}

int AnnotationDocument::undoStackDepth() const
{
    return m_history.undoList().size();
}

int AnnotationDocument::redoStackDepth() const
{
    return m_history.redoList().size();
}

QRectF AnnotationDocument::canvasRect() const
{
    return m_canvasRect;
}

void AnnotationDocument::setCanvas(const QRectF &rect, qreal dpr)
{
    // Don't allow an invalid canvas rect or device pixel ratio.
    if (rect.isEmpty()) {
        Log::warning() << '`' << std::source_location::current().function_name()
            << "`:\n\t`rect` is empty. This should not happen.";
        return;
    } else if (dpr <= 0) {
        Log::warning() << '`' << std::source_location::current().function_name()
            << "`:\n\t`dpr` <= 0. This should not happen.";
        return;
    }
    const bool posChanged = m_canvasRect.topLeft() != rect.topLeft();
    const bool sizeChanged = m_canvasRect.size() != rect.size();
    const bool dprChanged = m_imageDpr != dpr;
    if (posChanged || sizeChanged) {
        m_canvasRect = rect;
        Q_EMIT canvasRectChanged();
    }
    if (dprChanged) {
        m_imageDpr = dpr;
        Q_EMIT imageDprChanged();
    }
    if (sizeChanged || dprChanged) {
        m_imageSize = (rect.size() * dpr).toSize();
        m_annotationsImage = defaultImage(m_imageSize, dpr);
        Q_EMIT imageSizeChanged();
    }
    // Reset cropped image
    if (!m_baseImage.isNull()) {
        const auto imageDIRect = deviceIndependentRect(m_baseImage);
        if (m_canvasRect.contains(imageDIRect)) {
            m_croppedBaseImage = {};
        } else {
            const auto imageRect = G::rectScaled(m_canvasRect.intersected(imageDIRect), m_imageDpr).toRect();
            m_croppedBaseImage = m_baseImage.copy(imageRect);
        }
    } else if (!m_croppedBaseImage.isNull()) {
        m_croppedBaseImage = {};
    }
    // Unconditionally repaint the whole canvas area
    setRepaintRegion();
}

void AnnotationDocument::resetCanvas()
{
    setCanvas(deviceIndependentRect(m_baseImage), m_baseImage.devicePixelRatio());
}

QSizeF AnnotationDocument::imageSize() const
{
    return m_imageSize;
}

qreal AnnotationDocument::imageDpr() const
{
    return m_imageDpr;
}

QImage AnnotationDocument::baseImage() const
{
    return m_baseImage;
}

QImage AnnotationDocument::canvasBaseImage() const
{
    if (m_baseImage.isNull() || m_croppedBaseImage.isNull()) {
        return m_baseImage;
    }
    return m_croppedBaseImage;
}

void AnnotationDocument::setBaseImage(const QImage &image)
{
    if (m_baseImage.cacheKey() == image.cacheKey()) {
        return;
    }
    m_baseImage = image;
    resetCanvas();
}

void AnnotationDocument::cropCanvas(const QRectF &cropRect)
{
    // Can't crop to nothing
    if (cropRect.isEmpty()) {
        return;
    }

    // In the UI, (0,0) for the crop rect will be the top left of the current canvas rect.
    // A crop can only make the canvas smaller.
    auto newCanvasRect = cropRect.translated(m_canvasRect.topLeft()).intersected(m_canvasRect);
    if (newCanvasRect == m_canvasRect) {
        return;
    }

    auto newItem = std::make_shared<HistoryItem>();
    QPainterPath path;
    path.addRect(newCanvasRect);
    std::get<Traits::Geometry::Opt>(newItem->traits()).emplace(path);
    std::get<Traits::Meta::Crop::Opt>(newItem->traits()).emplace();
    const auto &undoList = m_history.undoList();
    for (auto it = std::ranges::crbegin(undoList); it != std::ranges::crend(undoList); ++it) {
        const auto item = *it;
        if (!item) {
            continue;
        }
        if (std::get<Traits::Meta::Crop::Opt>(item->traits()).has_value()) {
            HistoryItem::setItemRelations(item, newItem);
            break;
        }
    }
    setCanvas(newCanvasRect, m_imageDpr);
    addItem(newItem);
}

void AnnotationDocument::clearAnnotations()
{
    auto result = m_history.clearLists();
    m_tool->resetType();
    m_tool->resetNumber();
    deselectItem();
    setDimmed(false);
    if (result.undoListChanged) {
        Q_EMIT undoStackDepthChanged();
    }
    if (result.redoListChanged) {
        Q_EMIT redoStackDepthChanged();
    }
    setRepaintRegion(RepaintType::Annotations);
}

void AnnotationDocument::clear()
{
    clearAnnotations();
    setBaseImage({});
}

void AnnotationDocument::paintImageView(QPainter *painter, const QImage &image, const QRectF &viewport) const
{
    if (!painter || image.isNull()) {
        return;
    }
    // Enable smooth transform for fractional scales.
    painter->setRenderHint(QPainter::SmoothPixmapTransform, fmod(imageDpr(), 1) != 0);
    if (viewport.isNull()) {
        painter->drawImage(QPointF{0, 0}, image);
    } else {
        painter->drawImage({0, 0}, image, G::rectScaled(viewport, imageDpr()));
    }
}

void AnnotationDocument::paintAnnotations(QPainter *painter, const QRegion &region, std::optional<History::SubRange> range, const HistoryItem *insideLens, bool allowDim) const
{
    if (!painter || region.isEmpty()) {
        return;
    }
    const bool dim = m_dimmed && allowDim;
    if (dim) {
        paintDim(painter, region);
    }
    const auto &undoList = m_history.undoList();
    if (undoList.empty() || (range && range->empty())) {
        return;
    }
    if (!range) {
        range.emplace(undoList);
    }

    const auto begin = range->begin();
    const auto end = range->end();
    // Only highlighter needs the base image to be rendered underneath itself to function correctly.
    const bool hasHighlighter = std::any_of(begin, end, [this, &region](const HistoryItem::const_shared_ptr &item) {
        const auto &renderedItem = item == m_selectedItemWrapper->selectedItem() ? m_tempItem : item;
        if (!renderedItem) {
            return false;
        }
        auto &visual = std::get<Traits::Visual::Opt>(renderedItem->traits());
        if (!visual) {
            return false;
        }
        return std::get<Traits::Highlight::Opt>(renderedItem->traits()).has_value() //
            && m_history.itemVisible(item) && region.intersects(visual->rect.toAlignedRect());
    });
    if (hasHighlighter) {
        bool hasDifferentClip = false;
        QRegion oldRegion;
        if (painter->hasClipping()) {
            oldRegion = painter->clipRegion();
            hasDifferentClip = oldRegion != region;
            if (hasDifferentClip) {
                painter->setClipRegion(region);
            }
        }
        paintImageView(painter, m_baseImage);
        if (dim) {
            paintDim(painter, region);
        }
        if (hasDifferentClip) {
            painter->setClipRegion(oldRegion);
        }
    }
    bool skipLenses = false;
    for (auto it = begin; it != end; ++it) {
        const auto item = *it;
        skipLenses |= insideLens && item.get() == insideLens;
        if (!m_history.itemVisible(item)) {
            continue;
        }
        // Render the temporary item instead if this item is selected.
        const auto &renderedItem = item == m_selectedItemWrapper->selectedItem() ? m_tempItem : item;
        if (!renderedItem) {
            continue;
        }
        auto &lens = std::get<Traits::Lens::Opt>(renderedItem->traits());
        if (lens && skipLenses) {
            continue;
        }
        auto &visual = std::get<Traits::Visual::Opt>(renderedItem->traits());
        if (!region.intersects(visual->rect.toAlignedRect())) {
            continue;
        }

        painter->setRenderHints({QPainter::Antialiasing, QPainter::TextAntialiasing});
        painter->setPen(Qt::NoPen);
        painter->setBrush(Qt::NoBrush);

        auto &highlight = std::get<Traits::Highlight::Opt>(renderedItem->traits());
        painter->setCompositionMode(highlight ? highlight->compositionMode() : QPainter::CompositionMode_SourceOver);

        // Draw the shadow if existent
        auto &shadow = std::get<Traits::Shadow::Opt>(renderedItem->traits());
        if (shadow && shadow->enabled) {
            QImage image = shapeShadow(renderedItem->traits());
            painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter->drawImage(visual->rect, image);
        }

        auto &geometry = std::get<Traits::Geometry::Opt>(renderedItem->traits());
        if (auto &fillOpt = std::get<Traits::Fill::Opt>(renderedItem->traits())) {
            using namespace Traits;
            auto &fill = fillOpt.value();
            switch (fill.index()) {
            case Fill::Brush:
                painter->setBrush(std::get<Fill::Brush>(fill));
                painter->drawPath(Traits::fillPath(renderedItem->traits()));
                break;
            case Traits::Fill::Blur: {
                auto &blur = std::get<Fill::Blur>(fill);
                auto untilNow = History::SubRange{begin, it};
                auto getImage = [this, untilNow] {
                    return rangeImage(untilNow);
                };
                const auto &rect = geometry->path.boundingRect();
                const auto &image = blur.image(getImage, rect, imageDpr());
                painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
                painter->drawImage(rect, image);
                if (dim) {
                    paintDim(painter, region & rect.toAlignedRect());
                }
            } break;
            case Traits::Fill::Pixelate: {
                auto &pixelate = std::get<Fill::Pixelate>(fill);
                auto untilNow = History::SubRange{begin, it};
                auto getImage = [this, untilNow] {
                    return rangeImage(untilNow);
                };
                const auto &rect = geometry->path.boundingRect();
                const auto &image = pixelate.image(getImage, rect, imageDpr());
                painter->setRenderHint(QPainter::SmoothPixmapTransform, false);
                painter->drawImage(rect, image);
                if (dim) {
                    paintDim(painter, region & rect.toAlignedRect());
                }
            } break;
            default:
                break;
            }
        }

        if (lens && Traits::isValidTrait(geometry.value())) {
            // A brush instead of drawImage, for smooth edges on any shape.
            const auto lensRect = geometry->path.boundingRect();
            QBrush brush(lensImage(item.get(), renderedItem->traits(), {begin, end}, allowDim));
            auto transform = QTransform::fromTranslate(lensRect.x(), lensRect.y());
            transform.scale(1 / imageDpr(), 1 / imageDpr());
            brush.setTransform(transform);
            painter->setRenderHint(QPainter::SmoothPixmapTransform, false);
            painter->setBrush(brush);
            painter->drawPath(geometry->path);
        }

        if (auto &stroke = std::get<Traits::Stroke::Opt>(renderedItem->traits())) {
            painter->setBrush(highlight ? QBrush(highlight->color(stroke->pen.color())) : stroke->pen.brush());
            painter->drawPath(stroke->path);
        }

        if (std::get<Traits::Callout::Opt>(renderedItem->traits())) {
            painter->setBrush(Traits::calloutColor(renderedItem->traits()));
            painter->drawPath(Traits::calloutPointer(renderedItem->traits()));
        }

        auto &dimensions = std::get<Traits::Dimensions::Opt>(renderedItem->traits());
        if (dimensions && Traits::isValidTrait(geometry.value())) {
            const auto &pen = std::get<Traits::Stroke::Opt>(renderedItem->traits())->pen;
            painter->setBrush(Qt::NoBrush);
            painter->setPen(Traits::Dimensions::textColor(pen.color()));
            painter->setFont(Traits::Dimensions::font(pen.widthF()));
            const auto labels = dimensions->labels(geometry->path.boundingRect(), pen.widthF());
            for (const auto &label : labels) {
                painter->drawText(label.rect, Qt::AlignCenter | Qt::TextDontClip, label.text);
            }
        }

        if (auto &text = std::get<Traits::Text::Opt>(renderedItem->traits())) {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(text->brush.color());
            painter->setFont(text->font);
            painter->drawText(geometry->path.boundingRect(), text->textFlags(), text->text());
        }
    }
}

void AnnotationDocument::paintDim(QPainter *painter, const QRegion &region) const
{
    if (region.isEmpty()) {
        return;
    }
    // Made as a separate image, because the painter's image may already have content.
    const auto transform = painter->combinedTransform();
    const auto rect = transform.mapRect(QRectF(region.boundingRect())).toAlignedRect() //
        & QRect({0, 0}, QSize(painter->device()->width(), painter->device()->height()) * painter->device()->devicePixelRatio());
    if (rect.isEmpty()) {
        return;
    }
    QImage image(rect.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor::fromRgbF(0, 0, 0, dimStrength()));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setTransform(transform * QTransform::fromTranslate(-rect.x(), -rect.y()));
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    const auto margin = Traits::revealMargin;
    // All annotations, even if only some are painted, so that it's the same everywhere.
    for (const auto &item : m_history.undoList()) {
        const auto &renderedItem = item == m_selectedItemWrapper->selectedItem() ? m_tempItem : item;
        if (!renderedItem || !m_history.itemVisible(item)
            || !region.intersects(renderedItem->renderRect().adjusted(-margin, -margin, margin, margin).toAlignedRect())) {
            continue;
        }
        const auto reveals = Traits::reveals(renderedItem->traits());
        for (const auto &reveal : reveals) {
            p.setBrush(reveal.filled ? QBrush(Qt::black) : QBrush(Qt::NoBrush));
            p.setPen(reveal.lineWidth > 0 ? QPen(Qt::black, reveal.lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : QPen(Qt::NoPen));
            p.drawPath(reveal.path);
        }
    }
    p.end();

    painter->save();
    painter->setClipRegion(region, painter->hasClipping() ? Qt::IntersectClip : Qt::ReplaceClip);
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter->resetTransform();
    const auto dpr = painter->device()->devicePixelRatio();
    image.setDevicePixelRatio(dpr);
    painter->drawImage(QPointF(rect.topLeft()) / dpr, image);
    painter->restore();
}

bool AnnotationDocument::isDimmed() const
{
    return m_dimmed;
}

void AnnotationDocument::setDimmed(bool dimmed)
{
    if (m_dimmed == dimmed) {
        return;
    }
    m_dimmed = dimmed;
    Q_EMIT dimmedChanged();
    setRepaintRegion(RepaintType::Annotations);
}

qreal AnnotationDocument::dimStrength() const
{
    return std::clamp(Settings::dimStrength(), 0.0, 1.0);
}

void AnnotationDocument::setDimStrength(qreal strength)
{
    if (qFuzzyCompare(dimStrength(), strength)) {
        return;
    }
    Settings::setDimStrength(strength);
    Q_EMIT dimStrengthChanged();
    if (m_dimmed) {
        setRepaintRegion(RepaintType::Annotations);
    }
}

QImage AnnotationDocument::lensImage(const HistoryItem *item, const Traits::OptTuple &traits, History::SubRange range, bool allowDim) const
{
    const auto lensRect = Traits::geometryPathBounds(traits);
    const auto sourceRect = Traits::lensSourceRect(traits);
    const auto zoom = std::get<Traits::Lens::Opt>(traits)->zoom;
    const auto size = lensRect.size() * imageDpr();
    // The device pixel ratio is part of the scale instead, because brushes don't consider it.
    auto image = defaultImage({qCeil(size.width()), qCeil(size.height())}, 1);
    QPainter p(&image);
    p.scale(imageDpr() * zoom, imageDpr() * zoom);
    p.translate(-sourceRect.topLeft());
    // Without smoothing, so you can see the pixels. The annotations are painted at the larger size,
    // so they are sharp.
    const auto pixels = G::rectScaled(sourceRect, imageDpr()).toAlignedRect().intersected(m_baseImage.rect());
    if (!pixels.isEmpty()) {
        p.drawImage(G::rectScaled(pixels, 1 / imageDpr()), m_baseImage, pixels);
    }
    paintAnnotations(&p, sourceRect.toAlignedRect(), range, item, allowDim);
    p.end();
    return image;
}

QImage AnnotationDocument::annotationsImage()
{
    if (m_annotationsImage.isNull()) {
        return m_annotationsImage;
    }
    if (!m_repaintRegion.isEmpty()) {
        QPainter painter(&m_annotationsImage);
        // canvas rect top left should be (0,0) in annotations image
        painter.translate(-m_canvasRect.topLeft());
        // Set clip region to prevent over-painting shadows or semi-transparent annotations near the region.
        painter.setClipRegion(m_repaintRegion);
        // Clear mode is needed to actually clear the region.
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        // The painter is clipped to the region, so we can just use eraseRect.
        painter.eraseRect(m_repaintRegion.boundingRect());
        // Restore default composition mode.
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        paintAnnotations(&painter, m_repaintRegion);
        painter.end();
        m_repaintRegion = {};
    }
    return m_annotationsImage;
}

QImage AnnotationDocument::renderToImage()
{
    auto image = canvasBaseImage();
    QPainter painter(&image);
    paintImageView(&painter, annotationsImage());
    painter.end();
    ImageMetaData::setLogicalXY(image, m_canvasRect.x(), m_canvasRect.y());
    return image;
}

QImage AnnotationDocument::rangeImage(History::SubRange range) const
{
    auto image = m_baseImage;
    QPainter p(&image);
    // The result can be cached, but what is dimmed can change. It's dimmed afterwards instead.
    paintAnnotations(&p, deviceIndependentRect(m_baseImage).toAlignedRect(), range, nullptr, false);
    p.end();
    return image;
}

bool AnnotationDocument::isCurrentItemValid() const
{
    return m_history.currentItem() && m_history.currentItem()->isValid();
}

HistoryItem::shared_ptr AnnotationDocument::popCurrentItem()
{
    auto result = m_history.pop();
    if (result.item) {
        if (result.item == m_selectedItemWrapper->selectedItem().lock()) {
            deselectItem();
        }
        Q_EMIT undoStackDepthChanged();
        setRepaintRegion(result.item->renderRect());
    }
    if (result.redoListChanged) {
        Q_EMIT redoStackDepthChanged();
    }
    return result.item;
}

HistoryItem::const_shared_ptr AnnotationDocument::itemAt(const QRectF &rect) const
{
    const auto &undoList = m_history.undoList();
    // Precisely the first time so that users can get exactly what they click.
    for (auto it = std::ranges::crbegin(undoList); it != std::ranges::crend(undoList); ++it) {
        const auto item = *it;
        if (m_history.itemVisible(item)) {
            auto &interactive = std::get<Traits::Interactive::Opt>(item->traits());
            if (interactive->path.contains(rect.center())) {
                return item;
            }
        }
    }
    // If rect has no width or height
    if (rect.isNull()) {
        return nullptr;
    }
    // Forgiving if that failed so that you don't need to be perfect.
    for (auto it = std::ranges::crbegin(undoList); it != std::ranges::crend(undoList); ++it) {
        const auto item = *it;
        if (m_history.itemVisible(item)) {
            QPainterPath path(rect.topLeft());
            path.addEllipse(rect);
            auto &interactive = std::get<Traits::Interactive::Opt>(item->traits());
            if (interactive->path.intersects(path)) {
                return item;
            }
        }
    }
    return nullptr;
}

void AnnotationDocument::undo()
{
    const auto &undoList = m_history.undoList();
    const auto undoCount = undoList.size();
    if (!undoCount) {
        return;
    }

    auto currentItem = m_history.currentItem();
    auto prevItem = undoCount > 1 ? undoList[undoCount - 2] : nullptr;
    setRepaintRegion(currentItem->renderRect());
    if (prevItem) {
        setRepaintRegion(prevItem->renderRect());
    }
    if (auto text = std::get<Traits::Text::Opt>(currentItem->traits())) {
        if (text->index() == Traits::Text::Number) {
            m_tool->setNumber(std::get<Traits::Text::Number>(text.value()));
        }
    }
    if (std::get<Traits::Meta::Crop::Opt>(currentItem->traits()).has_value()) {
        auto parent = currentItem->parent().lock();
        if (parent) {
            setCanvas(Traits::geometryPathBounds(parent->traits()), m_imageDpr);
        } else if (!m_baseImage.isNull()) {
            resetCanvas();
        }
    }
    if (currentItem == m_selectedItemWrapper->selectedItem().lock()) {
        if (prevItem && currentItem->hasParent() && (prevItem == currentItem->parent())) {
            m_selectedItemWrapper->setSelectedItem(prevItem);
        } else {
            deselectItem();
        }
    }
    m_history.undo();

    Q_EMIT undoStackDepthChanged();
    Q_EMIT redoStackDepthChanged();
}

void AnnotationDocument::redo()
{
    const auto &redoList = m_history.redoList();
    if (redoList.empty()) {
        return;
    }

    auto currentItem = m_history.currentItem();
    auto nextItem = *std::ranges::crbegin(redoList);
    setRepaintRegion(nextItem->renderRect());
    if (currentItem) {
        setRepaintRegion(currentItem->renderRect());
    }
    if (auto text = std::get<Traits::Text::Opt>(nextItem->traits())) {
        if (text->index() == Traits::Text::Number) {
            m_tool->setNumber(std::get<Traits::Text::Number>(text.value()) + 1);
        }
    }
    if (std::get<Traits::Meta::Crop::Opt>(nextItem->traits()).has_value()) {
        setCanvas(Traits::geometryPathBounds(nextItem->traits()), m_imageDpr);
    }
    if (currentItem && currentItem == m_selectedItemWrapper->selectedItem()) {
        if (nextItem == currentItem->child()) {
            m_selectedItemWrapper->setSelectedItem(nextItem);
        } else {
            deselectItem();
        }
    }
    m_history.redo();

    Q_EMIT undoStackDepthChanged();
    Q_EMIT redoStackDepthChanged();
}

bool isAnyOfToolType(AnnotationTool::Tool type, auto... args)
{
    return ((type == args) || ...);
}

void AnnotationDocument::setPlacementBounds(const QRectF &rect)
{
    m_placementBounds = rect;
}

QRectF AnnotationDocument::placementBounds() const
{
    return m_placementBounds.isEmpty() ? m_canvasRect : m_placementBounds.intersected(m_canvasRect);
}

// Where to put the lens for a source: next to it, on the first side with enough space.
static QRectF placedLensRect(const QRectF &source, const QSizeF &size, qreal gap, const QRectF &bounds)
{
    const auto dx = (source.width() + size.width()) / 2 + gap;
    const auto dy = (source.height() + size.height()) / 2 + gap;
    const QPointF offsets[] = {{dx, 0}, {-dx, 0}, {0, dy}, {0, -dy}};
    QRectF best;
    qreal bestOverlap = 0;
    for (const auto &offset : offsets) {
        QRectF rect{{0, 0}, size};
        rect.moveCenter(source.center() + offset);
        rect.moveLeft(std::max(bounds.left(), std::min(rect.left(), bounds.right() - size.width())));
        rect.moveTop(std::max(bounds.top(), std::min(rect.top(), bounds.bottom() - size.height())));
        const auto overlapRect = rect.intersected(source);
        const auto overlap = overlapRect.width() * overlapRect.height();
        if (best.isNull() || overlap < bestOverlap) {
            best = rect;
            bestOverlap = overlap;
        }
        if (overlap <= 0) {
            break;
        }
    }
    return best;
}

void AnnotationDocument::beginItem(const QPointF &point)
{
    if (!m_tool->isCreationTool()) {
        return;
    }
    m_itemStart = point;

    // if the last item was not valid, discard it (for instance a rectangle with 0 size)
    if (!isCurrentItemValid()) {
        auto result = m_history.pop();
        if (result.item) {
            setRepaintRegion(result.item->renderRect());
        }
    }

    using enum AnnotationTool::Tool;
    using enum AnnotationTool::Option;
    HistoryItem temp;
    auto &geometry = std::get<Traits::Geometry::Opt>(temp.traits());
    geometry.emplace(QPainterPath{point});
    auto &interactive = std::get<Traits::Interactive::Opt>(temp.traits());
    interactive.emplace(QPainterPath{point});
    auto &visual = std::get<Traits::Visual::Opt>(temp.traits());
    visual.emplace(QRectF{point, point});

    auto toolType = m_tool->type();
    auto toolOptions = m_tool->options();
    if (toolType == BlurTool) {
        auto &fill = std::get<Traits::Fill::Opt>(temp.traits());
        fill.emplace(Traits::ImageEffects::Blur{m_tool->strength()});
    } else if (toolType == PixelateTool) {
        auto &fill = std::get<Traits::Fill::Opt>(temp.traits());
        fill.emplace(Traits::ImageEffects::Pixelate{m_tool->strength()});
    } else if (toolOptions.testFlag(FillOption)) {
        auto &fill = std::get<Traits::Fill::Opt>(temp.traits());
        fill.emplace(m_tool->fillColor());
    }

    if (toolOptions.testFlag(StrokeOption)) {
        auto &stroke = std::get<Traits::Stroke::Opt>(temp.traits());
        auto pen = Traits::Stroke::defaultPen();
        pen.setBrush(m_tool->strokeColor());
        pen.setWidthF(m_tool->strokeWidth());
        pen.setStyle(Qt::PenStyle(m_tool->lineStyle()));
        stroke.emplace(pen);
    }

    if (toolOptions.testFlag(ShadowOption)) {
        auto &shadow = std::get<Traits::Shadow::Opt>(temp.traits());
        shadow.emplace(m_tool->hasShadow());
    }

    if (isAnyOfToolType(toolType, FreehandTool, HighlighterTool)) {
        geometry->path = Traits::minPath(geometry->path);
    }
    if (toolType == HighlighterTool) {
        std::get<Traits::Highlight::Opt>(temp.traits()).emplace(m_tool->hasDarkBackground());
    } else if (toolType == ArrowTool) {
        std::get<Traits::Arrow::Opt>(temp.traits()).emplace();
    } else if (toolType == NumberTool) {
        std::get<Traits::Text::Opt>(temp.traits()).emplace(m_tool->number(), m_tool->fontColor(), m_tool->font());
        m_tool->setNumber(m_tool->number() + 1);
    } else if (toolType == TextTool || toolType == CommentTool) {
        std::get<Traits::Text::Opt>(temp.traits()).emplace(QString{}, m_tool->fontColor(), m_tool->font());
        if (toolType == CommentTool) {
            std::get<Traits::Callout::Opt>(temp.traits()).emplace(Traits::Callout::Style(m_tool->calloutStyle()));
        }
    } else if (toolType == MagnifierTool) {
        std::get<Traits::Lens::Opt>(temp.traits()).emplace(point, m_tool->zoom(), m_tool->hasRoundLens());
    } else if (toolType == DimensionsTool) {
        std::get<Traits::Dimensions::Opt>(temp.traits()).emplace(imageDpr(), placementBounds());
    }

    Traits::initOptTuple(temp.traits());

    auto newItem = std::make_shared<HistoryItem>(std::move(temp));
    setRepaintRegion(newItem->renderRect());
    addItem(newItem);
    m_selectedItemWrapper->setSelectedItem(newItem);
}

void AnnotationDocument::continueItem(const QPointF &point, ContinueOptions options)
{
    const auto &currentItem = m_history.currentItem();
    bool isSelected = m_selectedItemWrapper->selectedItem() == currentItem;
    const auto &item = isSelected ? m_tempItem : currentItem;
    if (!m_tool->isCreationTool() || !item || !Traits::canBeVisible(item->traits())) {
        return;
    }

    setRepaintRegion(item->renderRect());
    auto &geometry = std::get<Traits::Geometry::Opt>(item->traits());
    auto &path = geometry->path;
    switch (m_tool->type()) {
    case AnnotationTool::FreehandTool:
    case AnnotationTool::HighlighterTool: {
        auto prev = path.currentPosition();
        // smooth path as we go.
        path.quadTo(prev, (prev + point) / 2);
    } break;
    case AnnotationTool::LineTool:
    case AnnotationTool::ArrowTool: {
        auto count = path.elementCount();
        auto lastElement = path.elementAt(count - 1);
        QPointF endPoint = point;
        if (options & ContinueOption::SnapAngle) {
            const auto &prevElement = count > 1 ? path.elementAt(count - 2) : lastElement;
            QPointF posDiff = point - prevElement;
            if (qAbs(posDiff.x()) / 1.5 > qAbs(posDiff.y())) {
                // horizontal
                endPoint.setY(prevElement.y);
            } else if (qAbs(posDiff.x()) < qAbs(posDiff.y()) / 1.5) {
                // vertical
                endPoint.setX(prevElement.x);
            } else {
                // diagonal when 1/3 in between horizontal and vertical
                auto xSign = std::copysign(1.0, posDiff.x());
                auto ySign = std::copysign(1.0, posDiff.y());
                qreal max = qMax(qAbs(posDiff.x()), qAbs(posDiff.y()));
                endPoint = prevElement + QPointF(max * xSign, max * ySign);
            }
        }
        if (count > 1 && !lastElement.isMoveTo()) {
            path.setElementPositionAt(count - 1, endPoint.x(), endPoint.y());
        } else {
            path.lineTo(endPoint);
        }
    } break;
    case AnnotationTool::RectangleTool:
    case AnnotationTool::EllipseTool:
    case AnnotationTool::BlurTool:
    case AnnotationTool::PixelateTool: {
        const auto count = path.elementCount();
        // We always make the real start point the last point so we can easily keep it without
        // needing to keep a separate point or rectangle. Qt automatically moves the first MoveTo
        // element if one exists, so we can't just keep it at the start.
        auto start = path.currentPosition();
        // Can have a negative size with bottom right being visually top left.
        QRectF rect(start, point);
        if (options & ContinueOption::SnapAngle) {
            auto wSign = std::copysign(1.0, rect.width());
            auto hSign = std::copysign(1.0, rect.height());
            qreal max = qMax(qAbs(rect.width()), qAbs(rect.height()));
            rect.setSize({max * wSign, max * hSign});
        }

        if (options & ContinueOption::CenterResize) {
            if (count > 1) {
                auto oldBounds = path.boundingRect();
                rect.moveCenter(oldBounds.center());
            } else {
                rect.moveCenter(start);
            }
        }
        path.clear();
        if (m_tool->type() == AnnotationTool::EllipseTool) {
            path.addEllipse(rect);
        } else {
            path.addRect(rect);
        }
        // the top left is now the real start point
        path.moveTo(rect.topLeft());
    } break;
    case AnnotationTool::MagnifierTool: {
        // The user selects the source. The lens is placed automatically and can be moved later.
        auto delta = point - m_itemStart;
        if (options & ContinueOption::SnapAngle) {
            const auto max = std::max(std::abs(delta.x()), std::abs(delta.y()));
            delta = {std::copysign(max, delta.x()), std::copysign(max, delta.y())};
        }
        const auto source = QRectF(options & ContinueOption::CenterResize ? m_itemStart - delta : m_itemStart, m_itemStart + delta).normalized();
        auto &lens = std::get<Traits::Lens::Opt>(item->traits());
        if (source.width() < 2 || source.height() < 2) {
            path = QPainterPath{m_itemStart};
            break;
        }
        const auto bounds = placementBounds();
        // Use less zoom if the lens would be larger than the picture.
        const auto fittingZoom = std::floor(std::min(bounds.width() / source.width(), bounds.height() / source.height()));
        lens->zoom = std::clamp<qreal>(fittingZoom, Traits::Lens::minZoom, m_tool->zoom());
        lens->sourceCenter = source.center();
        const auto gap = std::max(24.0, m_tool->strokeWidth() * 4.0);
        path = lens->shape(placedLensRect(source, source.size() * lens->zoom, gap, bounds));
    } break;
    case AnnotationTool::DimensionsTool: {
        auto delta = point - m_itemStart;
        // Nothing for a click, but allow measuring only the width or height with a flat box.
        if (std::max(std::abs(delta.x()), std::abs(delta.y())) < 2) {
            path = QPainterPath{m_itemStart};
            break;
        }
        if (options & ContinueOption::SnapAngle) {
            const auto max = std::max(std::abs(delta.x()), std::abs(delta.y()));
            delta = {std::copysign(max, delta.x()), std::copysign(max, delta.y())};
        }
        const QRectF rect{options & ContinueOption::CenterResize ? m_itemStart - delta : m_itemStart, m_itemStart + delta};
        path.clear();
        path.addRect(std::get<Traits::Dimensions::Opt>(item->traits())->snapped(rect));
    } break;
    case AnnotationTool::CommentTool:
    case AnnotationTool::TextTool: {
        const auto count = path.elementCount();
        auto rect = path.boundingRect();
        if (count == 1) {
            // BUG: boundingRect won't have the correct position if the only element is a MoveTo.
            // Fixed in https://codereview.qt-project.org/c/qt/qtbase/+/534966.
            rect.moveTo(path.elementAt(0));
        }
        path.translate(point - QPointF{rect.x(), rect.center().y()});
    } break;
    case AnnotationTool::NumberTool: {
        const auto count = path.elementCount();
        auto rect = path.boundingRect();
        if (count == 1) {
            // BUG: boundingRect won't have the correct position if the only element is a MoveTo.
            // Fixed in https://codereview.qt-project.org/c/qt/qtbase/+/534966.
            rect.moveTo(path.elementAt(0));
        }
        path.translate(point - rect.center());
    } break;
    default:
        return;
    }

    Traits::clearForInit(item->traits());
    Traits::fastInitOptTuple(item->traits());

    if (isSelected) {
        *currentItem = *item;
        m_selectedItemWrapper->reset();
        m_selectedItemWrapper->setSelectedItem(currentItem);
    }
    setRepaintRegion(item->renderRect());
}

void AnnotationDocument::finishItem()
{
    const auto &currentItem = m_history.currentItem();
    bool isSelected = m_selectedItemWrapper->selectedItem() == currentItem;
    const auto &item = isSelected ? m_tempItem : currentItem;
    if (!m_tool->isCreationTool() || !item || !Traits::canBeVisible(item->traits())) {
        return;
    }

    Traits::initOptTuple(item->traits());
    if (isSelected) {
        *currentItem = *item;
        m_selectedItemWrapper->reset();
        m_selectedItemWrapper->setSelectedItem(currentItem);
        Q_EMIT selectedItemWrapperChanged(); // re-evaluate qml bindings
    }
}

void AnnotationDocument::selectItem(const QRectF &rect)
{
    const auto item = itemAt(rect);
    m_selectedItemWrapper->setSelectedItem(item);
    m_selectedItemWrapper->setMovingSource(item && std::get<Traits::Lens::Opt>(item->traits()) //
                                           && !Traits::geometryPath(item->traits()).contains(rect.center())
                                           && Traits::lensSourceRect(item->traits()).intersects(rect));
}

bool AnnotationDocument::selectMagnifier(const QRectF &rect)
{
    const auto item = itemAt(rect);
    if (!item || !std::get<Traits::Lens::Opt>(item->traits())) {
        return false;
    }
    selectItem(rect);
    return true;
}

void AnnotationDocument::deselectItem()
{
    m_selectedItemWrapper->setSelectedItem(nullptr);
}

void AnnotationDocument::deleteSelectedItem()
{
    auto selectedItem = m_selectedItemWrapper->selectedItem().lock();
    if (!selectedItem) {
        return;
    }

    auto newItem = std::make_shared<HistoryItem>();
    HistoryItem::setItemRelations(selectedItem, newItem);
    std::get<Traits::Meta::Delete::Opt>(newItem->traits()).emplace();
    addItem(newItem);
    deselectItem();
    setRepaintRegion(selectedItem->renderRect());
}

void AnnotationDocument::addItem(const HistoryItem::shared_ptr &item)
{
    auto result = m_history.push(item);
    if (result.undoListChanged) {
        Q_EMIT undoStackDepthChanged();
    }
    if (result.redoListChanged) {
        Q_EMIT redoStackDepthChanged();
    }
}

void AnnotationDocument::setRepaintRegion(const QRectF &changedRect, RepaintTypes types)
{
    if (changedRect.isNull()) {
        return;
    }
    auto rect = changedRect;
    if (m_dimmed) {
        // What an annotation reveals can be larger than itself.
        const auto margin = Traits::revealMargin;
        rect = rect.normalized().adjusted(-margin, -margin, margin, margin);
    }
    addRepaintRect(rect, types);
    // Magnifiers that show this area need to be repainted as well, and those that show them.
    QList<QRectF> changed{rect.normalized().adjusted(-1, -1, 1, 1)};
    QList<const HistoryItem *> found;
    for (qsizetype i = 0; i < changed.size(); ++i) {
        for (const auto &item : m_history.undoList()) {
            const auto &renderedItem = item == m_selectedItemWrapper->selectedItem() ? m_tempItem : item;
            if (!renderedItem || !std::get<Traits::Lens::Opt>(renderedItem->traits()) //
                || found.contains(item.get()) || !m_history.itemVisible(item) //
                || !Traits::lensSourceRect(renderedItem->traits()).intersects(changed[i])) {
                continue;
            }
            found.append(item.get());
            const auto lensRect = Traits::geometryPathBounds(renderedItem->traits());
            addRepaintRect(lensRect, types);
            changed.append(lensRect);
        }
    }
}

void AnnotationDocument::addRepaintRect(const QRectF &rect, RepaintTypes types)
{
    if (rect.isNull() || !m_canvasRect.intersects(rect)) {
        // No point in trying to transform or add to the region if not in the canvas rect.
        return;
    }
    // HACK: workaround not always repainting everywhere it should with fractional scaling.
    auto biggerRect = rect.normalized().adjusted(-1, -1, 0, 0).toAlignedRect();
    /* QRegion has a QRect overload for operator+=, but not for operator|=.
     *
     * `region += rect` is not the same as `region = region.united(rect)`. It will try to add the
     * rect directly instead of making a copy of itself with the rect added.
     *
     * QRegion only works with ints, so we need to convert the rect to image coordinates or ensure
     * The region contains a bit more than the rect with toAlignedRect.
     * We normalize the rect because operator+= will no-op if `rect.isEmpty()`.
     * `QRectF::isEmpty()` is true when the size is 0 or negative.
     */
    if (!m_canvasRect.intersects(biggerRect)) {
        // No point in trying to transform or add to the region if true.
        return;
    }
    const bool emitRepaintNeeded = m_repaintRegion.isEmpty() || m_lastRepaintTypes != types;
    m_repaintRegion += biggerRect;
    m_lastRepaintTypes = types;
    if (emitRepaintNeeded) {
        Q_EMIT repaintNeeded(m_lastRepaintTypes);
    }
}

void AnnotationDocument::setRepaintRegion(RepaintTypes types)
{
    const bool emitRepaintNeeded = m_repaintRegion.isEmpty() || m_lastRepaintTypes != types;
    m_repaintRegion = m_canvasRect.toAlignedRect();
    m_lastRepaintTypes = types;
    if (emitRepaintNeeded) {
        Q_EMIT repaintNeeded(m_lastRepaintTypes);
    }
}

//////////////////////////

SelectedItemWrapper::SelectedItemWrapper(AnnotationDocument *document)
    : QObject(document)
    , m_document(document)
{
    // The default target depends on the text.
    connect(this, &SelectedItemWrapper::mousePathChanged, this, &SelectedItemWrapper::calloutTargetChanged);
}

SelectedItemWrapper::~SelectedItemWrapper()
{
}

HistoryItem::const_weak_ptr SelectedItemWrapper::selectedItem() const
{
    return m_selectedItem;
}

void SelectedItemWrapper::setSelectedItem(const HistoryItem::const_shared_ptr &historyItem)
{
    if (m_selectedItem == historyItem //
        || (historyItem && !Traits::canBeVisible(historyItem->traits()))) {
        return;
    }

    m_selectedItem = historyItem;
    if (historyItem) {
        auto &temp = m_document->m_tempItem;
        temp = std::make_shared<HistoryItem>(*historyItem);
        m_options.setFlag(AnnotationTool::StrokeOption, //
                          std::get<Traits::Stroke::Opt>(temp->traits()).has_value());

        auto &fill = std::get<Traits::Fill::Opt>(temp->traits());
        m_options.setFlag(AnnotationTool::FillOption, //
                          fill.has_value() && fill->index() == Traits::Fill::Brush);
        m_options.setFlag(AnnotationTool::StrengthOption, //
                          fill.has_value()
                              && (fill->index() == Traits::Fill::Blur //
                                  || fill->index() == Traits::Fill::Pixelate));

        auto &text = std::get<Traits::Text::Opt>(temp->traits());
        m_options.setFlag(AnnotationTool::FontOption, text.has_value());
        m_options.setFlag(AnnotationTool::TextOption, //
                          text && text->index() == Traits::Text::String);
        m_options.setFlag(AnnotationTool::NumberOption, //
                          text && text->index() == Traits::Text::Number);

        m_options.setFlag(AnnotationTool::ShadowOption, //
                          std::get<Traits::Shadow::Opt>(temp->traits()).has_value());
        m_options.setFlag(AnnotationTool::LineStyleOption, //
                          std::get<Traits::Stroke::Opt>(temp->traits()) && !std::get<Traits::Highlight::Opt>(temp->traits()));
        m_options.setFlag(AnnotationTool::CalloutOption, //
                          std::get<Traits::Callout::Opt>(temp->traits()).has_value());
        m_options.setFlag(AnnotationTool::HighlightOption, //
                          std::get<Traits::Highlight::Opt>(temp->traits()).has_value());
        m_options.setFlag(AnnotationTool::MagnifierOption, //
                          std::get<Traits::Lens::Opt>(temp->traits()).has_value());
    } else {
        reset();
    }
    // all bindings using the selectedItem property should be re-evalulated when emitted
    Q_EMIT m_document->selectedItemWrapperChanged();
}

void SelectedItemWrapper::transform(qreal dx, qreal dy, Qt::Edges edges)
{
    auto selectedItem = m_selectedItem.lock();
    auto &temp = m_document->m_tempItem;
    if (!selectedItem || !temp || (qFuzzyIsNull(dx) && qFuzzyIsNull(dy))) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    auto &oldPath = std::get<Traits::Geometry::Opt>(selectedItem->traits())->path;
    auto &path = std::get<Traits::Geometry::Opt>(temp->traits())->path;
    auto &oldLens = std::get<Traits::Lens::Opt>(selectedItem->traits());
    auto &dimensions = std::get<Traits::Dimensions::Opt>(temp->traits());
    if (dimensions) {
        // The canvas or selected region can be different now.
        dimensions->bounds = m_document->placementBounds();
    }
    if (oldLens && m_movingSource && edges.toInt() == 0) {
        std::get<Traits::Lens::Opt>(temp->traits())->sourceCenter = oldLens->sourceCenter + QPointF{dx, dy};
        Traits::reInitTraits(temp->traits());
    } else if (edges.toInt() == 0 //
        || edges.testFlags({Qt::TopEdge, Qt::LeftEdge, Qt::RightEdge, Qt::BottomEdge})) {
        const auto pathDelta = path.boundingRect().topLeft() - oldPath.boundingRect().topLeft();
        QTransform transform;
        transform.translate(dx - pathDelta.x(), dy - pathDelta.y());
        // This is less expensive since we don't regenerate stroke or mousePath when translating.
        Traits::transformTraits(transform, temp->traits());
    } else {
        const auto oldRect = oldPath.boundingRect();
        const auto leftEdge = edges.testFlag(Qt::LeftEdge);
        const auto topEdge = edges.testFlag(Qt::TopEdge);
        const auto newRect = oldRect.adjusted(leftEdge ? dx : 0, //
                                              topEdge ? dy : 0,
                                              edges.testFlag(Qt::RightEdge) ? dx : 0,
                                              edges.testFlag(Qt::BottomEdge) ? dy : 0);
        auto scale = Traits::scaleForSize(oldRect.size(), newRect.size());
        auto translation = Traits::unTranslateScale(scale.sx, scale.sy, oldRect.topLeft());
        translation.dx += leftEdge || oldRect.width() == 0 ? dx : 0;
        translation.dy += topEdge || oldRect.height() == 0 ? dy : 0;
        // Translate before scale to avoid scaling translation.
        auto transform = QTransform::fromTranslate(translation.dx, translation.dy);
        transform.scale(scale.sx, scale.sy);
        path = transform.map(oldPath);
        if (dimensions) {
            const auto rect = dimensions->snapped(newRect);
            path.clear();
            path.addRect(rect);
        }
        Traits::reInitTraits(temp->traits());
    }
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT mousePathChanged();
}

bool SelectedItemWrapper::commitChanges()
{
    auto selectedItem = m_selectedItem.lock();
    auto &temp = m_document->m_tempItem;
    if (!selectedItem || !temp || !temp->isValid() //
        || temp->traits() == selectedItem->traits()) {
        return false;
    }

    if (!selectedItem->isValid() && selectedItem == m_document->m_history.currentItem()) {
        auto result = m_document->m_history.pop();
        if (result.redoListChanged) {
            Q_EMIT m_document->redoStackDepthChanged();
        }
    } else {
        HistoryItem::setItemRelations(selectedItem, temp);
    }
    m_document->addItem(temp);
    setSelectedItem(temp);
    return true;
}

bool SelectedItemWrapper::reset()
{
    auto &temp = m_document->m_tempItem;
    if (!hasSelection() && m_options == AnnotationTool::NoOptions) {
        return {};
    }
    bool selectionChanged = false;
    auto selectedItem = m_selectedItem.lock();
    if (selectedItem) {
        selectionChanged = true;
        m_document->setRepaintRegion(selectedItem->renderRect());
    }
    if (temp) {
        m_document->setRepaintRegion(temp->renderRect());
    }
    temp.reset();
    m_selectedItem.reset();
    m_options = AnnotationTool::NoOptions;
    // Not emitting selectedItemWrapperChanged.
    // Use the return value to determine if that should be done when necessary.
    return selectionChanged;
}

bool SelectedItemWrapper::hasSelection() const
{
    return !m_selectedItem.expired() && m_document->m_tempItem;
}

AnnotationTool::Options SelectedItemWrapper::options() const
{
    return m_options;
}

int SelectedItemWrapper::strokeWidth() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::StrokeOption) || !temp) {
        return 0;
    }
    auto &stroke = std::get<Traits::Stroke::Opt>(temp->traits());
    return stroke->pen.widthF();
}

void SelectedItemWrapper::setStrokeWidth(int width)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::StrokeOption) || !temp) {
        return;
    }
    auto &stroke = std::get<Traits::Stroke::Opt>(temp->traits());
    if (stroke->pen.widthF() == width) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    stroke->pen.setWidthF(width);
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT strokeWidthChanged();
    Q_EMIT mousePathChanged();
}

QColor SelectedItemWrapper::strokeColor() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::StrokeOption) || !temp) {
        return {};
    }
    auto &stroke = std::get<Traits::Stroke::Opt>(temp->traits());
    return stroke->pen.color();
}

void SelectedItemWrapper::setStrokeColor(const QColor &color)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::StrokeOption) || !temp) {
        return;
    }
    auto &stroke = std::get<Traits::Stroke::Opt>(temp->traits());
    if (stroke->pen.color() == color) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    stroke->pen.setColor(color);
    if (std::get<Traits::Text::Opt>(temp->traits())) {
        // The box around text is only there if it can be seen.
        Traits::reInitTraits(temp->traits());
        Q_EMIT mousePathChanged();
    }
    Q_EMIT strokeColorChanged();
    m_document->setRepaintRegion(temp->renderRect());
}

QColor SelectedItemWrapper::fillColor() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::FillOption) || !temp) {
        return {};
    }
    auto &fill = std::get<Traits::Fill::Opt>(temp->traits()).value();
    auto &brush = std::get<Traits::Fill::Brush>(fill);
    return brush.color();
}

void SelectedItemWrapper::setFillColor(const QColor &color)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::FillOption) || !temp) {
        return;
    }
    auto &fill = std::get<Traits::Fill::Opt>(temp->traits()).value();
    auto &brush = std::get<Traits::Fill::Brush>(fill);
    if (brush.color() == color) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    brush = color;
    if (std::get<Traits::Text::Opt>(temp->traits())) {
        // The box around text is only there if it can be seen.
        Traits::reInitTraits(temp->traits());
        Q_EMIT mousePathChanged();
    }
    Q_EMIT fillColorChanged();
    m_document->setRepaintRegion(temp->renderRect());
}

qreal SelectedItemWrapper::strength() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::StrengthOption) || !temp) {
        return {};
    }
    auto &fill = std::get<Traits::Fill::Opt>(temp->traits()).value();
    if (auto blur = std::get_if<Traits::Fill::Blur>(&fill)) {
        return blur->strength();
    } else if (auto pixelate = std::get_if<Traits::Fill::Pixelate>(&fill)) {
        return pixelate->strength();
    }
    return 0;
}

void SelectedItemWrapper::setStrength(qreal strength)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::StrengthOption) || !temp) {
        return;
    }
    auto &fill = std::get<Traits::Fill::Opt>(temp->traits()).value();
    if (auto blur = std::get_if<Traits::Fill::Blur>(&fill); blur && blur->strength() != strength) {
        blur->setStrength(strength);
        Q_EMIT strengthChanged();
        m_document->setRepaintRegion(temp->renderRect());
    } else if (auto pixelate = std::get_if<Traits::Fill::Pixelate>(&fill); pixelate && pixelate->strength() != strength) {
        pixelate->setStrength(strength);
        Q_EMIT strengthChanged();
        m_document->setRepaintRegion(temp->renderRect());
    }
}

QFont SelectedItemWrapper::font() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::FontOption) || !temp) {
        return {};
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    return text->font;
}

void SelectedItemWrapper::setFont(const QFont &font)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::FontOption) || !temp) {
        return;
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    if (text->font == font) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    text->font = font;
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT fontChanged();
    Q_EMIT mousePathChanged();
}

QColor SelectedItemWrapper::fontColor() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::FontOption) || !temp) {
        return {};
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    return text->brush.color();
}

void SelectedItemWrapper::setFontColor(const QColor &color)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::FontOption) || !temp) {
        return;
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    if (text->brush.color() == color) {
        return;
    }
    text->brush = color;
    Q_EMIT fontColorChanged();
    m_document->setRepaintRegion(temp->renderRect());
}

int SelectedItemWrapper::number() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::NumberOption) || !temp) {
        return 0;
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    const auto *number = std::get_if<Traits::Text::Number>(&text.value());
    return number ? *number : 0;
}

void SelectedItemWrapper::setNumber(int number)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::NumberOption) || !temp) {
        return;
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    const auto *oldNumber = std::get_if<Traits::Text::Number>(&text.value());
    if (!oldNumber || *oldNumber == number) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    text.value().emplace<Traits::Text::Number>(number);
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT numberChanged();
    Q_EMIT mousePathChanged();
}

QString SelectedItemWrapper::text() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::TextOption) || !temp) {
        return {};
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    const auto *string = std::get_if<Traits::Text::String>(&text.value());
    return string ? *string : QString{};
}

void SelectedItemWrapper::setText(const QString &string)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::TextOption) || !temp) {
        return;
    }
    auto &text = std::get<Traits::Text::Opt>(temp->traits());
    const auto *oldString = std::get_if<Traits::Text::String>(&text.value());
    if (!oldString || *oldString == string) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    text.value().emplace<Traits::Text::String>(string);
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT textChanged();
    Q_EMIT mousePathChanged();
}

bool SelectedItemWrapper::hasShadow() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::ShadowOption) || !temp) {
        return false;
    }
    auto &shadow = std::get<Traits::Shadow::Opt>(temp->traits());
    return shadow ? shadow->enabled : false;
}

void SelectedItemWrapper::setShadow(bool enabled)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::ShadowOption) || !temp) {
        return;
    }
    auto &shadow = std::get<Traits::Shadow::Opt>(temp->traits());
    if (shadow->enabled == enabled) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    shadow->enabled = enabled;
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT shadowChanged();
}

int SelectedItemWrapper::zoom() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::MagnifierOption) || !temp) {
        return 0;
    }
    return qRound(std::get<Traits::Lens::Opt>(temp->traits())->zoom);
}

void SelectedItemWrapper::setZoom(int zoom)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::MagnifierOption) || !temp || zoom < 1 || this->zoom() == zoom) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    auto &lens = std::get<Traits::Lens::Opt>(temp->traits());
    auto &path = std::get<Traits::Geometry::Opt>(temp->traits())->path;
    const auto oldRect = path.boundingRect();
    QRectF rect{{0, 0}, oldRect.size() * zoom / lens->zoom};
    rect.moveCenter(oldRect.center());
    lens->zoom = zoom;
    path = lens->shape(rect);
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT zoomChanged();
    Q_EMIT mousePathChanged();
}

bool SelectedItemWrapper::hasRoundLens() const
{
    auto &temp = m_document->m_tempItem;
    return m_options.testFlag(AnnotationTool::MagnifierOption) && temp && std::get<Traits::Lens::Opt>(temp->traits())->round;
}

void SelectedItemWrapper::setRoundLens(bool round)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::MagnifierOption) || !temp || hasRoundLens() == round) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    auto &lens = std::get<Traits::Lens::Opt>(temp->traits());
    auto &path = std::get<Traits::Geometry::Opt>(temp->traits())->path;
    lens->round = round;
    path = lens->shape(path.boundingRect());
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT roundLensChanged();
    Q_EMIT mousePathChanged();
}

bool SelectedItemWrapper::hasDarkBackground() const
{
    auto &temp = m_document->m_tempItem;
    return m_options.testFlag(AnnotationTool::HighlightOption) && temp && std::get<Traits::Highlight::Opt>(temp->traits())->darkBackground;
}

void SelectedItemWrapper::setDarkBackground(bool dark)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::HighlightOption) || !temp || hasDarkBackground() == dark) {
        return;
    }
    std::get<Traits::Highlight::Opt>(temp->traits())->darkBackground = dark;
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT darkBackgroundChanged();
}

int SelectedItemWrapper::lineStyle() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::LineStyleOption) || !temp) {
        return Qt::SolidLine;
    }
    return std::get<Traits::Stroke::Opt>(temp->traits())->pen.style();
}

void SelectedItemWrapper::setLineStyle(int style)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::LineStyleOption) || !temp || lineStyle() == style //
        || style < Qt::SolidLine || style > Qt::DotLine) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    std::get<Traits::Stroke::Opt>(temp->traits())->pen.setStyle(Qt::PenStyle(style));
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT lineStyleChanged();
    Q_EMIT mousePathChanged();
}

int SelectedItemWrapper::calloutStyle() const
{
    auto &temp = m_document->m_tempItem;
    return m_options.testFlag(AnnotationTool::CalloutOption) && temp ? std::get<Traits::Callout::Opt>(temp->traits())->style : 0;
}

void SelectedItemWrapper::setCalloutStyle(int style)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::CalloutOption) || !temp || calloutStyle() == style //
        || style < 0 || style >= Traits::Callout::NStyles) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    std::get<Traits::Callout::Opt>(temp->traits())->style = Traits::Callout::Style(style);
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT calloutStyleChanged();
}

bool SelectedItemWrapper::hasCalloutTarget() const
{
    auto &temp = m_document->m_tempItem;
    return m_options.testFlag(AnnotationTool::CalloutOption) && temp && std::get<Traits::Callout::Opt>(temp->traits())->target;
}

QPointF SelectedItemWrapper::calloutTarget() const
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::CalloutOption) || !temp) {
        return {};
    }
    if (auto &target = std::get<Traits::Callout::Opt>(temp->traits())->target) {
        return *target;
    }
    // Below the comment, until the user drags it from there
    const auto rect = temp->renderRect();
    return {Traits::geometryPathBounds(temp->traits()).center().x(), rect.bottom() + 12};
}

void SelectedItemWrapper::setCalloutTarget(const QPointF &target)
{
    auto &temp = m_document->m_tempItem;
    if (!m_options.testFlag(AnnotationTool::CalloutOption) || !temp) {
        return;
    }
    m_document->setRepaintRegion(temp->renderRect());
    std::get<Traits::Callout::Opt>(temp->traits())->target = target;
    Traits::reInitTraits(temp->traits());
    m_document->setRepaintRegion(temp->renderRect());
    Q_EMIT calloutTargetChanged();
}

void SelectedItemWrapper::setMovingSource(bool movingSource)
{
    m_movingSource = movingSource;
}

AnnotationTool::Tool SelectedItemWrapper::toolType() const
{
    using enum AnnotationTool::Tool;
    if (!hasSelection()) {
        return NoTool;
    }
    auto &traits = m_document->m_tempItem->traits();
    if (auto &text = std::get<Traits::Text::Opt>(traits)) {
        return text->index() == Traits::Text::Number ? NumberTool : std::get<Traits::Callout::Opt>(traits) ? CommentTool : TextTool;
    } else if (std::get<Traits::Lens::Opt>(traits)) {
        return MagnifierTool;
    } else if (std::get<Traits::Dimensions::Opt>(traits)) {
        return DimensionsTool;
    } else if (std::get<Traits::Highlight::Opt>(traits)) {
        return HighlighterTool;
    } else if (std::get<Traits::Arrow::Opt>(traits)) {
        return ArrowTool;
    } else if (auto &fill = std::get<Traits::Fill::Opt>(traits)) {
        return fill->index() == Traits::Fill::Blur ? BlurTool : fill->index() == Traits::Fill::Pixelate ? PixelateTool : RectangleTool;
    }
    return FreehandTool;
}

QPainterPath SelectedItemWrapper::mousePath() const
{
    auto &temp = m_document->m_tempItem;
    if (!hasSelection()) {
        return {};
    }
    if (std::get<Traits::Lens::Opt>(temp->traits())) {
        // The handles are for the lens. The source follows its size.
        return Traits::geometryPath(temp->traits());
    }
    if (m_options.testFlag(AnnotationTool::TextOption)) {
        // The text editor uses this. The background is larger.
        return Traits::geometryPath(temp->traits());
    }
    if (std::get<Traits::Dimensions::Opt>(temp->traits())) {
        // The handles are for the measured area, without the labels.
        return Traits::geometryPath(temp->traits());
    }
    return Traits::interactivePath(temp->traits());
}

QDebug operator<<(QDebug debug, const SelectedItemWrapper *wrapper)
{
    QDebugStateSaver stateSaver(debug);
    debug.nospace();
    debug << "SelectedItemWrapper(";
    if (!wrapper) {
        return debug << "0x0)";
    }
    debug << (const void *)wrapper;
    debug << ",\n  selectedItem=" << wrapper->selectedItem().lock().get();
    debug << ')';
    return debug;
}

#include <moc_AnnotationDocument.cpp>
