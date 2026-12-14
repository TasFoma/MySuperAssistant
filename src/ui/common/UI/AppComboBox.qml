import QtQuick
import QtQuick.Controls.Basic as Controls
import Msa.Ui.Common 1.0

Controls.ComboBox {
    id: control
    implicitHeight: Theme.controlHeight
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    palette.buttonText: Theme.text
    palette.text: Theme.text
    palette.base: Theme.surface
    palette.button: Theme.raised
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText
    palette.mid: Theme.secondaryText
    palette.dark: Theme.secondaryText
    contentItem: Text {
        text: control.displayText
        color: control.enabled ? Theme.text : Theme.disabledText
        font: control.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        leftPadding: Theme.spaceMedium
        rightPadding: control.indicator.width + Theme.spaceLarge
    }
    background: Rectangle {
        color: control.enabled ? Theme.raised : Theme.disabledSurface
        radius: Theme.radiusControl
        border.color: control.activeFocus ? Theme.focusBorder : Theme.border
    }
    delegate: Controls.ItemDelegate {
        required property int index
        required property var modelData
        width: control.width
        implicitHeight: Theme.controlHeight
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: modelData
            color: parent.highlighted ? Theme.accentText : Theme.text
            font: control.font
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
        background: Rectangle { color: parent.highlighted ? Theme.accent : Theme.raised }
    }
    popup: Controls.Popup {
        popupType: Controls.Popup.Item
        y: control.height
        width: control.width
        padding: Theme.spaceTiny
        margins: Theme.spaceSmall
        implicitHeight: Math.min(contentItem.implicitHeight + padding * 2, Theme.dropdownMaximumHeight)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            Controls.ScrollIndicator.vertical: Controls.ScrollIndicator {}
        }
        background: Rectangle { color: Theme.raised; border.color: Theme.border; radius: Theme.radiusControl }
    }
}
