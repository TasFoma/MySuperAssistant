import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

ColumnLayout {
    id: root
    required property var client
    objectName: "plannerQueuePanel"
    visible: client.pendingPlannerEntries.length > 0 || client.plannerSyncError.length > 0 || client.reminderDeliveryStatus.length > 0
    spacing: Theme.spaceSmall

    RowLayout {
        Layout.fillWidth: true
        Text {
            Layout.fillWidth: true
            text: "Ожидают синхронизации: " + root.client.pendingPlannerEntries.length
            color: Theme.secondaryText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
        }
        AppButton {
            objectName: "retryPlannerSyncButton"
            text: "Повторить"
            tone: "secondary"
            enabled: root.client.online
            onClicked: root.client.retryPlannerSync()
        }
    }
    Controls.ScrollView {
        id: queueScroll
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(queueRows.implicitHeight, Theme.controlHeight * 3)
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            id: queueRows
            width: queueScroll.availableWidth
            spacing: Theme.spaceSmall
            Repeater {
                model: root.client.pendingPlannerEntries
                ColumnLayout {
                    id: pendingRow
                    required property var modelData
                    Layout.fillWidth: true
                    Text {
                    Layout.fillWidth: true
                    text: (pendingRow.modelData.synchronized ? "Синхронизировано · " : "Ожидает синхронизации · ") + pendingRow.modelData.kind + ": " + pendingRow.modelData.title
                        + (pendingRow.modelData.details ? " · " + pendingRow.modelData.details : "")
                        + (pendingRow.modelData.error ? "\nНе синхронизировано: " + pendingRow.modelData.error : "")
                    color: pendingRow.modelData.error ? Theme.danger : Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.Wrap
                    }
                    Flow {
                        spacing: Theme.spaceSmall
                        visible: pendingRow.modelData.error.length > 0
                        Layout.fillWidth: true
                        AppButton {
                            text: "Оставить местную"
                            tone: "secondary"
                            onClicked: root.client.resolvePlannerConflict(pendingRow.modelData.operationId, true)
                        }
                        AppButton {
                            text: "Версия сервера"
                            tone: "secondary"
                            onClicked: { root.selectedConflict = pendingRow.modelData.operationId; conflictDialog.open(); }
                        }
                    }
                }
            }
        }
    }
    Text {
        Layout.fillWidth: true
        text: root.client.plannerSyncError || "Все изменения уже работают на этом устройстве. Сервер нужен для обмена с другими устройствами."
        color: Theme.secondaryText
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }
    Text {
        Layout.fillWidth: true
        visible: root.client.reminderDeliveryStatus.length > 0
        text: root.client.reminderDeliveryStatus
        color: Theme.secondaryText
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }
    property string selectedConflict: ""
    Controls.Dialog {
        id: conflictDialog
        title: "Выбрать серверную версию?"
        modal: true
        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.spaceLarge, Theme.controlHeight * 7)
        contentItem: ColumnLayout {
            Text {
                Layout.fillWidth: true
                text: "Местная запись будет заменена серверной версией. Продолжить?"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }
            AppButton { text: "Выбрать серверную"; onClicked: { root.client.resolvePlannerConflict(root.selectedConflict, false); conflictDialog.close(); } }
            AppButton { text: "Отмена"; tone: "secondary"; onClicked: conflictDialog.close() }
        }
    }
}
