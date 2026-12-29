/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

#pragma once

#include "AnnotationDocument.h"

#include <QIcon>

/**
 * A named set of options for a tool. Options that aren't set stay as they are.
 */
struct AnnotationPreset {
    QString name;
    std::optional<int> strokeWidth{};
    std::optional<QColor> strokeColor{};
    std::optional<QColor> fillColor{};
    std::optional<QFont> font{};
    std::optional<QColor> fontColor{};
    std::optional<qreal> strength{};
    std::optional<bool> shadow{};
    std::optional<int> zoom{};
    std::optional<bool> roundLens{};
    std::optional<bool> darkBackground{};
    std::optional<int> lineStyle{};
    std::optional<int> calloutStyle{};

    bool operator==(const AnnotationPreset &other) const = default;

    // The user's presets if they were changed, or else the default ones. Tools with the same
    // options share them: freehand, line and arrow; rectangle and ellipse.
    static QList<AnnotationPreset> presetsForType(AnnotationTool::Tool type);
    static QList<AnnotationPreset> defaultPresetsForType(AnnotationTool::Tool type);
    // Saving the default presets is the same as resetting.
    static void savePresets(AnnotationTool::Tool type, const QList<AnnotationPreset> &presets);

    // All options of the selected annotation or the current tool.
    static AnnotationPreset fromCurrent(const AnnotationDocument *document, const QString &name = {});

    // A small sample of the colors
    QIcon icon(qreal dpr) const;

    // The tool that the options are shown for: that of the selected annotation if there is one
    // that can be changed, or else the current tool.
    static AnnotationTool::Tool currentType(const AnnotationDocument *document);

    // Change the selected annotation (as one undoable change) or the current tool, like the
    // options in the toolbar. Both for text, so that the next text looks like the current one.
    void apply(AnnotationDocument *document) const;
};
