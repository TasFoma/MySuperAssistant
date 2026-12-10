import QtQuick
import QtQuick.Controls.Basic as Controls

Controls.ComboBox {
    id: control
    implicitHeight: Theme.controlHeight
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontBody
    palette.button: Theme.raised
    palette.buttonText: Theme.text
    palette.base: Theme.surface
    palette.text: Theme.text
    palette.highlight: Theme.accent
    palette.highlightedText: Theme.accentText
    palette.mid: Theme.secondaryText
    palette.dark: Theme.secondaryText
    palette.light: Theme.focusBorder
    background: Rectangle {
        color: Theme.raised
        radius: Theme.radiusControl
        border.color: control.activeFocus ? Theme.focusBorder : Theme.border
        border.width: control.activeFocus ? Theme.focusWidth : Theme.borderWidth
    }
    delegate: Controls.ItemDelegate {
        required property int index
        width: control.width
        implicitHeight: Math.max(Theme.controlHeight, contentItem.implicitHeight + Theme.spaceSmall * 2)
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            text: control.textAt(parent.index)
            textFormat: Text.PlainText
            color: parent.highlighted ? Theme.accentText : Theme.text
            font: control.font
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignVCenter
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
