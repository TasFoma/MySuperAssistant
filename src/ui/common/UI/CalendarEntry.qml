import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

Controls.AbstractButton {
    id: root
    required property var entry
    property bool dense: false
    objectName: "calendarEntry_" + entry.identifier + "_" + entry.originalDate
    implicitHeight: dense ? Theme.controlHeight : Theme.calendarEntryHeight
    padding: Theme.spaceSmall
    Accessible.name: entry.title + ", " + entry.timeLabel
    background: Rectangle {
        radius: Theme.radiusControl
        color: root.hovered ? Theme.hover : Theme.calendarCategorySurfaces[root.entry.category]
        border.color: root.visualFocus ? Theme.focusBorder : Theme.calendarCategoryColors[root.entry.category]
        border.width: root.visualFocus ? Theme.focusWidth : Theme.borderWidth
        Rectangle {
            width: Theme.spaceTiny
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.margins: Theme.spaceTiny
            radius: Theme.spaceTiny
            color: Theme.calendarCategoryColors[root.entry.category]
        }
    }
    contentItem: Column {
        spacing: Theme.spaceTiny
        Text {
            width: parent.width
            text: (root.entry.kind === "task" ? (root.entry.done ? "☑ " : "□ ") : "") + root.entry.title
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: root.dense ? Theme.fontSmall : Theme.fontBody
            font.weight: Theme.fontWeightStrong
            font.strikeout: root.entry.done
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: !root.dense || root.height > Theme.controlHeight
            text: root.entry.timeLabel + (root.entry.exception ? " · изменено" : "")
            color: Theme.secondaryText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
        }
    }
}
