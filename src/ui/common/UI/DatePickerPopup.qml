import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

Controls.Popup {
    id: picker
    required property var dateModel
    property real safeTop: 0
    property real safeBottom: 0
    property real safeLeft: 0
    property real safeRight: 0
    objectName: "plannerDatePicker"
    parent: Controls.Overlay.overlay
    modal: true
    focus: true
    padding: Theme.spaceMedium
    width: Math.min(Theme.calendarDetailsWidth, parent ? parent.width - Theme.spacePage - safeLeft - safeRight : Theme.calendarDetailsWidth)
    height: Math.min(content.implicitHeight + padding * 2, parent ? parent.height - Theme.spacePage - safeTop - safeBottom : Theme.desktopHeight)
    x: parent ? (parent.width - width + safeLeft - safeRight) / 2 : 0
    y: parent ? (parent.height - height + safeTop - safeBottom) / 2 : 0
    background: Rectangle { color: Theme.surface; radius: Theme.radiusCard; border.color: Theme.border }
    onClosed: { if (dateModel.active) dateModel.cancel(); }
    onOpened: dateScroll.forceActiveFocus()
    Connections {
        target: picker.dateModel
        function onChanged() {
            if (picker.dateModel.active) picker.open(); else picker.close();
        }
    }
    contentItem: Controls.ScrollView {
        id: dateScroll
        clip: true
        contentWidth: availableWidth
        focus: true
        Keys.onReleased: function(event) {
            if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) { picker.dateModel.cancel(); event.accepted = true; }
        }
        ColumnLayout {
            id: content
            width: dateScroll.availableWidth
            spacing: Theme.spaceSmall
            RowLayout {
                Layout.fillWidth: true
                AppButton { text: "‹"; tone: "secondary"; Accessible.name: "Предыдущий месяц"; onClicked: picker.dateModel.shiftMonth(-1) }
                Text {
                    Layout.fillWidth: true
                    text: picker.dateModel.title
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                }
                AppButton { text: "›"; tone: "secondary"; Accessible.name: "Следующий месяц"; onClicked: picker.dateModel.shiftMonth(1) }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: Theme.calendarColumns
                columnSpacing: Theme.spaceTiny
                rowSpacing: Theme.spaceTiny
                Repeater {
                    model: ["Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"]
                    Text {
                        required property string modelData
                        Layout.fillWidth: true
                        text: modelData
                        horizontalAlignment: Text.AlignHCenter
                        color: Theme.secondaryText
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }
                }
                Repeater {
                    model: picker.dateModel.cells
                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        Layout.minimumWidth: 0
                        padding: Theme.spaceTiny
                        text: modelData.label
                        tone: modelData.selected ? "primary" : "secondary"
                        opacity: modelData.inMonth ? 1 : Theme.calendarOtherMonthOpacity
                        Accessible.name: modelData.date + (modelData.today ? ", сегодня" : "")
                        objectName: "datePickerDay_" + modelData.date
                        onClicked: picker.dateModel.choose(modelData.date)
                    }
                }
            }
            RowLayout {
                AppButton { text: "Сегодня"; onClicked: picker.dateModel.today() }
                AppButton { text: "Отмена"; tone: "secondary"; onClicked: picker.dateModel.cancel() }
            }
        }
    }
}
