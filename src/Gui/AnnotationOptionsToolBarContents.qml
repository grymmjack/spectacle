/* SPDX-FileCopyrightText: 2022 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.spectacle.private
import "Annotations"

Row {
    id: root

    readonly property AnnotationDocument document: SpectacleCore.annotationDocument
    readonly property AnnotationTool tool: document.tool
    readonly property SelectedItemWrapper selectedItem: document.selectedItem

    readonly property bool useSelectionOptions: tool.type === AnnotationTool.SelectTool || ((tool.options & AnnotationTool.TextOption) && selectedItem.options & AnnotationTool.TextOption)
    readonly property int options: useSelectionOptions ? selectedItem.options : tool.options
    property int displayMode: QQC.AbstractButton.TextBesideIcon
    property int focusPolicy: Qt.StrongFocus
    readonly property bool mirrored: effectiveLayoutDirection === Qt.RightToLeft

    clip: childrenRect.width > width || childrenRect.height > height
    spacing: Kirigami.Units.mediumSpacing

    Timer {
        id: commitChangesTimer
        interval: 250
        onTriggered: root.selectedItem.commitChanges()
    }

    Connections {
        target: root.document
        function onSelectedItemWrapperChanged() {
            commitChangesTimer.stop()
        }
    }

    component ToolButton: QQC.ToolButton {
        implicitHeight: QmlUtils.iconTextButtonHeight
        width: display === QQC.ToolButton.IconOnly ? height : implicitWidth
        focusPolicy: root.focusPolicy
        display: root.displayMode
        QQC.ToolTip.text: text
        QQC.ToolTip.visible: (hovered || pressed) && display === QQC.ToolButton.IconOnly
        QQC.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    ToolButton {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.options !== AnnotationTool.NoOptions
        display: QQC.ToolButton.TextOnly
        text: i18nc("@action:button menu with presets for the annotation tool", "Presets")
        down: pressed || PresetsMenu.visible
        Accessible.role: Accessible.ButtonMenu
        onPressed: PresetsMenu.popupPresets(this)
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.options !== AnnotationTool.NoOptions
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // stroke
        id: strokeLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.StrokeOption
        sourceComponent: Row {
            spacing: root.spacing

            QQC.CheckBox {
                anchors.verticalCenter: parent.verticalCenter
                text: i18n("Stroke:")
                checked: colorRect.color.a > 0
                onToggled: if (root.useSelectionOptions) {
                    root.selectedItem.strokeColor.a = checked
                    commitChangesTimer.restart()
                    if ((root.tool.options & AnnotationTool.TextOption)) {
                        root.tool.strokeColor = root.selectedItem.strokeColor
                    }
                } else {
                    root.tool.strokeColor.a = checked
                }
            }

            QQC.SpinBox {
                id: spinBox
                function setStrokeWidth() {
                    if (root.useSelectionOptions && root.selectedItem.strokeWidth !== spinBox.value) {
                        root.selectedItem.strokeWidth = spinBox.value
                        commitChangesTimer.restart()
                        if (root.tool.options & AnnotationTool.TextOption) {
                            root.tool.strokeWidth = spinBox.value
                        }
                    } else {
                        root.tool.strokeWidth = spinBox.value
                    }
                }
                anchors.verticalCenter: parent.verticalCenter
                from: fillLoader.active ? 0 : 1
                to: 99
                stepSize: 1
                value: root.useSelectionOptions ? root.selectedItem.strokeWidth : root.tool.strokeWidth
                textFromValue: (value, locale) => {
                    // we don't use the locale here because the px suffix
                    // needs to be treated as a translatable string, which
                    // doesn't take into account the locale passed in here.
                    // but it's going to be the application locale
                    // which ki18n uses so it doesn't matter that much
                    // unless someone decides to set the locale for a specific
                    // part of spectacle in the future.
                    return i18ncp("px: pixels", "%1px", "%1px", Math.round(value))
                }
                valueFromText: (text, locale) => {
                    return Number.fromLocaleString(locale, text.replace(/\D/g,''))
                }
                QQC.ToolTip.text: i18n("Stroke Width")
                QQC.ToolTip.visible: hovered
                QQC.ToolTip.delay: Kirigami.Units.toolTipDelay
                // not using onValueModified because of https://bugreports.qt.io/browse/QTBUG-91281
                /* When we change the value of the control, we set the corresponding property in the
                 * annotation tool or selected annotation (if we have a selected annotation).
                 * If we have a selected annotation, we then restart a timer to commit the change as
                 * a new undoable item.
                 * We delay the call for doing the things above to prevent the property in the
                 * selected annotation from being set to the control's value before the control's
                 * value is set to the value from the selected annotation when changing selected
                 * annotations.
                 * If we don't do this, the property for a selected annotation can be unintentionally
                 * set to the value from the previous selected action.
                 * In the initial patch porting to Qt Quick, I originally used a Binding object with
                 * `delayed: true`, but that actually didn't prevent the issue. For some reason,
                 * using callLater in a signal handler did, so that's what I went with.
                 */
                onValueChanged: Qt.callLater(setStrokeWidth)
                Binding {
                    target: spinBox.contentItem
                    property: "horizontalAlignment"
                    value: Text.AlignRight
                    restoreMode: Binding.RestoreNone
                }
            }

            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.IconOnly
                QQC.ToolTip.text: i18n("Stroke Color")
                Rectangle { // should we use some kind of image provider instead?
                    id: colorRect
                    anchors.centerIn: parent
                    width: Kirigami.Units.gridUnit
                    height: Kirigami.Units.gridUnit
                    radius: height / 2
                    color: root.useSelectionOptions ? root.selectedItem.strokeColor : root.tool.strokeColor
                    border.color: Qt.rgba(parent.palette.windowText.r,
                                          parent.palette.windowText.g,
                                          parent.palette.windowText.b, 0.5)
                    border.width: 1
                }
                onClicked: {
                    contextWindow.showColorDialog(AnnotationTool.StrokeOption)
                }
            }

            QQC.ButtonGroup {
                id: lineStyleGroup
            }

            Repeater {
                model: root.options & AnnotationTool.LineStyleOption ? [
                    {style: Qt.SolidLine, name: i18nc("@info:tooltip line style", "Solid Line"), dashes: 1},
                    {style: Qt.DashLine, name: i18nc("@info:tooltip line style", "Dashed Line"), dashes: 3},
                    {style: Qt.DotLine, name: i18nc("@info:tooltip line style", "Dotted Line"), dashes: 5}
                ] : []
                ToolButton {
                    id: lineStyleButton
                    required property var modelData
                    anchors.verticalCenter: parent.verticalCenter
                    display: QQC.ToolButton.IconOnly
                    text: modelData.name
                    QQC.ButtonGroup.group: lineStyleGroup
                    checkable: true
                    checked: (root.useSelectionOptions ? root.selectedItem.lineStyle : root.tool.lineStyle) === modelData.style
                    onClicked: {
                        if (root.useSelectionOptions) {
                            root.selectedItem.lineStyle = modelData.style
                            commitChangesTimer.restart()
                        }
                        // Only has an effect if the tool has this option
                        root.tool.lineStyle = modelData.style
                    }
                    Row {
                        anchors.centerIn: parent
                        spacing: 2
                        Repeater {
                            model: lineStyleButton.modelData.dashes
                            Rectangle {
                                readonly property int count: lineStyleButton.modelData.dashes
                                width: count === 1 ? 18 : count === 3 ? 5 : 2
                                height: 2
                                color: lineStyleButton.palette.windowText
                            }
                        }
                    }
                }
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: strokeLoader.visible && (root.options & ~AnnotationTool.StrokeOption) > AnnotationTool.StrokeOption
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // fill
        id: fillLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.FillOption
        sourceComponent: Row {
            spacing: root.spacing

            QQC.CheckBox {
                anchors.verticalCenter: parent.verticalCenter
                text: i18n("Fill:")
                checked: colorRect.color.a > 0
                onToggled: if (root.useSelectionOptions) {
                    root.selectedItem.fillColor.a = checked
                    commitChangesTimer.restart()
                    if ((root.tool.options & AnnotationTool.TextOption)) {
                        root.tool.fillColor = root.selectedItem.fillColor
                    }
                } else {
                    root.tool.fillColor.a = checked
                }
            }

            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.IconOnly
                QQC.ToolTip.text: i18n("Fill Color")
                Rectangle {
                    id: colorRect
                    anchors.centerIn: parent
                    width: Kirigami.Units.gridUnit
                    height: Kirigami.Units.gridUnit
                    radius: height / 2
                    color: root.useSelectionOptions ? root.selectedItem.fillColor : root.tool.fillColor
                    border.color: Qt.rgba(parent.palette.windowText.r,
                                          parent.palette.windowText.g,
                                          parent.palette.windowText.b, 0.5)
                    border.width: 1
                }
                onClicked: {
                    contextWindow.showColorDialog(AnnotationTool.FillOption)
                }
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: fillLoader.visible && (root.options & ~AnnotationTool.FillOption) > AnnotationTool.FillOption
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // strength
        id: strengthLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.StrengthOption
        sourceComponent: Row {
            spacing: root.spacing
            leftPadding: spacing
            rightPadding: spacing

            QQC.Label {
                width: dprRound(implicitWidth)
                anchors.verticalCenter: parent.verticalCenter
                text: i18nc("@label:slider strength of effect", "Strength:")
            }

            QQC.Slider {
                id: slider
                readonly property real strength: root.useSelectionOptions ? root.selectedItem.strength : root.tool.strength
                anchors.verticalCenter: parent.verticalCenter
                function setStrength() {
                    if (root.useSelectionOptions && root.selectedItem.strength !== slider.value) {
                        root.selectedItem.strength = slider.value
                        commitChangesTimer.restart()
                    } else {
                        root.tool.strength = slider.value
                    }
                }
                height: QmlUtils.iconTextButtonHeight
                from: 0
                to: 1
                value: strength
                QQC.ToolTip.text: i18nc("@info:tooltip", "The strength of the effect.")
                QQC.ToolTip.visible: hovered
                QQC.ToolTip.delay: Kirigami.Units.toolTipDelay
                onMoved: setStrength()
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: strengthLoader.visible && (root.options & ~AnnotationTool.StrengthOption) > AnnotationTool.StrengthOption
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // font
        id: fontLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.FontOption
        sourceComponent: Row {
            spacing: root.spacing

            QQC.Label {
                leftPadding: root.mirrored ? 0 : parent.spacing
                rightPadding: root.mirrored ? parent.spacing : 0
                width: contextWindow.dprRound(implicitWidth)
                anchors.verticalCenter: parent.verticalCenter
                text: i18n("Font:")
            }

            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: contextWindow.dprRound(implicitContentWidth)
                display: QQC.ToolButton.TextOnly
                contentItem: QQC.Label {
                    readonly property font currentFont: root.useSelectionOptions ? root.selectedItem.font : root.tool.font
                    leftPadding: Kirigami.Units.mediumSpacing
                    rightPadding: leftPadding
                    font.family: currentFont.family
                    font.styleName: currentFont.styleName
                    text: root.tool.hasPixelSize(currentFont) ?
                        i18nc("%1 font family, %2 font pixel size", "%1 %2px", font.family, currentFont.pixelSize) :
                        font.styleName !== "" ?
                        i18ncp("%2 font family, %3 font style name, %1 font point size", "%2 %3 %1pt", "%2 %3 %1pts", currentFont.pointSize, font.family, font.styleName) :
                        i18ncp("%2 font family %1 font point size", "%2 %1pt", "%2 %1pts", currentFont.pointSize, font.family)
                    elide: Text.ElideNone
                    wrapMode: Text.NoWrap
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: contextWindow.showFontDialog()
            }

            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.IconOnly
                QQC.ToolTip.text: i18n("Font Color")
                Rectangle {
                    id: colorRect
                    anchors.centerIn: parent
                    width: Kirigami.Units.gridUnit
                    height: Kirigami.Units.gridUnit
                    radius: height / 2
                    color: root.useSelectionOptions ? root.selectedItem.fontColor : root.tool.fontColor
                    border.color: Qt.rgba(parent.palette.windowText.r,
                                          parent.palette.windowText.g,
                                          parent.palette.windowText.b, 0.5)
                    border.width: 1
                }
                onClicked: {
                    contextWindow.showColorDialog(AnnotationTool.FontOption)
                }
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: fontLoader.visible && (root.options & ~AnnotationTool.FontOption) > AnnotationTool.FontOption
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // stroke
        id: numberLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.NumberOption
        sourceComponent: Row {
            spacing: root.spacing

            QQC.Label {
                leftPadding: root.mirrored ? 0 : parent.spacing
                rightPadding: root.mirrored ? parent.spacing : 0
                width: contextWindow.dprRound(implicitWidth)
                anchors.verticalCenter: parent.verticalCenter
                text: i18n("Number:")
            }

            QQC.SpinBox {
                id: spinBox
                readonly property int number: root.useSelectionOptions ? root.selectedItem.number : root.tool.number
                anchors.verticalCenter: parent.verticalCenter
                function setNumber() {
                    if (root.useSelectionOptions && root.selectedItem.number !== spinBox.value) {
                        root.selectedItem.number = spinBox.value
                        commitChangesTimer.restart()
                    } else {
                        root.tool.number = spinBox.value
                    }
                }
                from: -99
                to: Math.max(999, number + 1)
                stepSize: 1
                value: number
                QQC.ToolTip.text: i18n("Number for number annotations")
                QQC.ToolTip.visible: hovered
                QQC.ToolTip.delay: Kirigami.Units.toolTipDelay
                // not using onValueModified because of https://bugreports.qt.io/browse/QTBUG-91281
                onValueChanged: Qt.callLater(setNumber)
                Binding {
                    target: spinBox.contentItem
                    property: "horizontalAlignment"
                    value: Text.AlignRight
                    restoreMode: Binding.RestoreNone
                }
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: numberLoader.visible && (root.options & ~AnnotationTool.NumberOption) > AnnotationTool.NumberOption
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // highlighter
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.HighlightOption
        sourceComponent: Row {
            id: highlighterRow
            readonly property bool darkBackground: root.useSelectionOptions ? root.selectedItem.darkBackground : root.tool.darkBackground
            function setDarkBackground(dark) {
                if (root.useSelectionOptions) {
                    root.selectedItem.darkBackground = dark
                    commitChangesTimer.restart()
                } else {
                    root.tool.darkBackground = dark
                }
            }
            spacing: root.spacing

            QQC.ButtonGroup {
                id: backgroundGroup
            }

            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.TextOnly
                text: i18nc("@action:button highlighter for light backgrounds", "Light BG")
                QQC.ToolTip.text: i18nc("@info:tooltip", "Highlight dark text on a light background")
                QQC.ToolTip.visible: hovered
                QQC.ButtonGroup.group: backgroundGroup
                checkable: true
                checked: !highlighterRow.darkBackground
                onClicked: highlighterRow.setDarkBackground(false)
            }
            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.TextOnly
                text: i18nc("@action:button highlighter for dark backgrounds", "Dark BG")
                QQC.ToolTip.text: i18nc("@info:tooltip", "Highlight light text on a dark background")
                QQC.ToolTip.visible: hovered
                QQC.ButtonGroup.group: backgroundGroup
                checkable: true
                checked: highlighterRow.darkBackground
                onClicked: highlighterRow.setDarkBackground(true)
            }
        }
    }

    Loader { // comment
        id: calloutLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.CalloutOption
        sourceComponent: Row {
            spacing: root.spacing

            QQC.ButtonGroup {
                id: calloutGroup
            }

            Repeater {
                // In the order of Traits::Callout::Style
                model: [
                    {name: i18nc("@info:tooltip how a comment points at something", "Arrow"), icon: "draw-arrow"},
                    {name: i18nc("@info:tooltip how a comment points at something", "Line with Dot"), icon: ""},
                    {name: i18nc("@info:tooltip how a comment points at something", "Speech Bubble"), icon: "dialog-messages"}
                ]
                ToolButton {
                    required property var modelData
                    required property int index
                    anchors.verticalCenter: parent.verticalCenter
                    display: QQC.ToolButton.IconOnly
                    text: modelData.name
                    icon.name: modelData.icon
                    Item { // there's no icon for a line with a dot
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        visible: modelData.icon === ""
                        Rectangle {
                            anchors.centerIn: parent
                            width: 18
                            height: 1.5
                            rotation: -45
                            antialiasing: true
                            color: palette.windowText
                        }
                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            width: 6
                            height: 6
                            radius: 3
                            color: palette.windowText
                        }
                    }
                    QQC.ButtonGroup.group: calloutGroup
                    checkable: true
                    checked: (root.useSelectionOptions ? root.selectedItem.calloutStyle : root.tool.calloutStyle) === index
                    onClicked: {
                        if (root.useSelectionOptions) {
                            root.selectedItem.calloutStyle = index
                            commitChangesTimer.restart()
                        }
                        root.tool.calloutStyle = index
                    }
                }
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: calloutLoader.visible && shadowCheckBox.visible
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // magnifier
        id: magnifierLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.options & AnnotationTool.MagnifierOption
        sourceComponent: Row {
            id: magnifierRow
            readonly property bool roundLens: root.useSelectionOptions ? root.selectedItem.roundLens : root.tool.roundLens
            function setRoundLens(round) {
                if (root.useSelectionOptions) {
                    root.selectedItem.roundLens = round
                    commitChangesTimer.restart()
                } else {
                    root.tool.roundLens = round
                }
            }
            spacing: root.spacing

            QQC.ButtonGroup {
                id: lensShapeGroup
            }

            QQC.Label {
                leftPadding: root.mirrored ? 0 : parent.spacing
                rightPadding: root.mirrored ? parent.spacing : 0
                width: contextWindow.dprRound(implicitWidth)
                anchors.verticalCenter: parent.verticalCenter
                text: i18nc("@label:spinbox", "Zoom:")
            }

            QQC.SpinBox {
                id: spinBox
                readonly property int zoom: root.useSelectionOptions ? root.selectedItem.zoom : root.tool.zoom
                anchors.verticalCenter: parent.verticalCenter
                function setZoom() {
                    if (root.useSelectionOptions && root.selectedItem.zoom !== spinBox.value) {
                        root.selectedItem.zoom = spinBox.value
                        commitChangesTimer.restart()
                    } else {
                        root.tool.zoom = spinBox.value
                    }
                }
                from: 2
                to: 10
                stepSize: 1
                value: zoom
                textFromValue: (value, locale) => i18nc("magnification, such as 3x", "%1x", value)
                valueFromText: (text, locale) => Number.fromLocaleString(locale, text.replace(/\D/g,''))
                QQC.ToolTip.text: i18nc("@info:tooltip", "How much larger the magnifier shows things")
                QQC.ToolTip.visible: hovered
                QQC.ToolTip.delay: Kirigami.Units.toolTipDelay
                // not using onValueModified because of https://bugreports.qt.io/browse/QTBUG-91281
                onValueChanged: Qt.callLater(setZoom)
                Binding {
                    target: spinBox.contentItem
                    property: "horizontalAlignment"
                    value: Text.AlignRight
                    restoreMode: Binding.RestoreNone
                }
            }

            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.IconOnly
                text: i18nc("@action:button magnifier shape", "Circle")
                icon.name: "draw-ellipse"
                QQC.ButtonGroup.group: lensShapeGroup
                checkable: true
                checked: magnifierRow.roundLens
                onClicked: magnifierRow.setRoundLens(true)
            }
            ToolButton {
                anchors.verticalCenter: parent.verticalCenter
                display: QQC.ToolButton.IconOnly
                text: i18nc("@action:button magnifier shape", "Box")
                icon.name: "draw-rectangle"
                QQC.ButtonGroup.group: lensShapeGroup
                checkable: true
                checked: !magnifierRow.roundLens
                onClicked: magnifierRow.setRoundLens(false)
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: magnifierLoader.visible && shadowCheckBox.visible
        height: QmlUtils.iconTextButtonHeight
    }

    QQC.CheckBox {
        id: shadowCheckBox
        anchors.verticalCenter: parent.verticalCenter
        visible: root.options & AnnotationTool.ShadowOption
        text: i18n("Shadow")
        checked: {
            if ((root.tool.options & AnnotationTool.TextOption) && root.selectedItem.options & AnnotationTool.TextOption) {
                return root.tool.shadow;
            } else if (root.useSelectionOptions) {
                return root.selectedItem.shadow;
            } else {
                return root.tool.shadow;
            }
        }
        onToggled: {
            let changed = false
            if ((root.tool.options & AnnotationTool.TextOption) && root.selectedItem.options & AnnotationTool.TextOption) {
                changed = root.selectedItem.shadow !== checked
                root.selectedItem.shadow = checked;
                root.tool.shadow = checked;
            } else if (root.useSelectionOptions) {
                changed = root.selectedItem.shadow !== checked
                root.selectedItem.shadow = checked;
            } else {
                root.tool.shadow = checked;
            }
            if (changed) {
                commitChangesTimer.restart();
            }
        }
    }

    QQC.ToolSeparator {
        anchors.verticalCenter: parent.verticalCenter
        visible: dimLoader.visible && root.options !== AnnotationTool.NoOptions
        height: QmlUtils.iconTextButtonHeight
    }

    Loader { // dim, for the whole picture instead of a tool
        id: dimLoader
        anchors.verticalCenter: parent.verticalCenter
        visible: active
        active: root.document.dimmed
        sourceComponent: Row {
            spacing: root.spacing
            leftPadding: spacing
            rightPadding: spacing

            QQC.Label {
                width: contextWindow.dprRound(implicitWidth)
                anchors.verticalCenter: parent.verticalCenter
                text: i18nc("@label:slider how dark", "Dim:")
            }

            QQC.Slider {
                anchors.verticalCenter: parent.verticalCenter
                width: Kirigami.Units.gridUnit * 6
                height: QmlUtils.iconTextButtonHeight
                from: 0.1
                to: 1
                value: root.document.dimStrength
                QQC.ToolTip.text: i18nc("@info:tooltip", "How dark everything without annotations is. All the way to the right is black.")
                QQC.ToolTip.visible: hovered
                QQC.ToolTip.delay: Kirigami.Units.toolTipDelay
                onMoved: root.document.dimStrength = value
            }
        }
    }
}
