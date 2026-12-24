/* SPDX-FileCopyrightText: 2026 Rick Christy <grymmjack@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import QtQuick.Controls as QQC
import QtQuick.Window
import org.kde.kirigami as Kirigami

/**
 * Shown during a scrolling screenshot: an outline around the area and a status label.
 * Everything here has to stay outside of the area, or it ends up in the screenshot.
 */
Item {
    id: root
    required property QtObject capture
    required property rect area

    focus: true
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return
            || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            root.capture.stop()
        }
        event.accepted = true
    }

    Rectangle {
        readonly property int gap: 1
        color: "transparent"
        border.color: palette.highlight
        border.width: 2
        x: root.area.x - border.width - gap
        y: root.area.y - border.width - gap
        width: root.area.width + (border.width + gap) * 2
        height: root.area.height + (border.width + gap) * 2
    }

    Rectangle {
        id: status
        readonly property int margin: Kirigami.Units.largeSpacing
        readonly property bool fitsBelow: root.area.bottom + margin + height <= root.height
        readonly property bool fitsAbove: root.area.top - margin - height >= 0
        readonly property bool fitsRight: root.area.right + margin + width <= root.width
        readonly property bool fitsLeft: root.area.left - margin - width >= 0
        visible: fitsBelow || fitsAbove || fitsRight || fitsLeft
        x: {
            if (fitsBelow || fitsAbove) {
                const centered = root.area.x + (root.area.width - width) / 2
                return Math.round(Math.max(0, Math.min(centered, root.width - width)))
            }
            return Math.round(fitsRight ? root.area.right + margin : root.area.left - margin - width)
        }
        y: {
            if (fitsBelow) {
                return Math.round(root.area.bottom + margin)
            } else if (fitsAbove) {
                return Math.round(root.area.top - margin - height)
            }
            return Math.round(Math.max(0, root.area.bottom - height))
        }
        width: Math.ceil(label.implicitWidth) + Kirigami.Units.largeSpacing * 2
        height: Math.ceil(label.implicitHeight) + Kirigami.Units.largeSpacing
        radius: Kirigami.Units.cornerRadius
        color: palette.window
        border.color: palette.highlight

        QQC.Label {
            id: label
            anchors.centerIn: parent
            text: root.capture.capturedHeight > 0
                ? i18nc("@info:status %1 is a height in pixels", "Scrolling… %1 px. Press Esc to stop here.", root.capture.capturedHeight)
                : i18nc("@info:status", "Scrolling… Press Esc to stop here.")
        }
    }
}
