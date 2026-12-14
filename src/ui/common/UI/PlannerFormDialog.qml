import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

Controls.Popup {
    id: plannerPopup
    required property var editor
    property bool confirmDiscard: false
    property real safeTop: 0
    property real safeBottom: 0
    property real safeLeft: 0
    property real safeRight: 0
    objectName: "plannerDialog"
    parent: Controls.Overlay.overlay
    x: parent ? (parent.width - width + safeLeft - safeRight) / 2 : 0
    y: parent ? (parent.height - height + safeTop - safeBottom) / 2 : 0
    modal: true
    focus: true
    closePolicy: Controls.Popup.NoAutoClose
    padding: Theme.spaceLarge
    width: Math.min(Theme.formWidth, parent ? parent.width - Theme.spacePage - safeLeft - safeRight : Theme.formWidth)
    height: Math.min(contents.implicitHeight + topPadding + bottomPadding, parent ? parent.height - Theme.spacePage - safeTop - safeBottom : Theme.desktopHeight)
    background: Rectangle {
        color: Theme.surface
        border.color: Theme.border
        radius: Theme.radiusCard
    }
    Connections {
        target: plannerPopup.editor
        function onFormChanged() {
            if (plannerPopup.editor.active) {
                plannerPopup.open();
            } else {
                plannerPopup.close();
            }
        }
    }
    Component.onCompleted: {
        if (editor.active)
            open();
    }
    contentItem: Controls.ScrollView {
        id: scroll
        objectName: "plannerFormScroll"
        Keys.onReleased: function (event) {
            if (plannerPopup.confirmDiscard && (event.key === Qt.Key_Back || event.key === Qt.Key_Escape)) {
                if (Qt.inputMethod.visible) {
                    Qt.inputMethod.hide();
                } else if (plannerPopup.editor.discardRequested) {
                    plannerPopup.editor.keepEditing();
                } else {
                    plannerPopup.editor.requestCancel(plannerPopup.confirmDiscard);
                }
                event.accepted = true;
            }
        }

        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            id: contents
            width: scroll.availableWidth
            spacing: Theme.spaceMedium
            SectionHeader {
                visible: !plannerPopup.editor.discardRequested
                Layout.fillWidth: true
                title: plannerPopup.editor.heading
                description: plannerPopup.editor.explanation
            }
            Repeater {
                model: plannerPopup.editor.fields
                ColumnLayout {
                    id: field
                    required property var modelData
                    visible: !plannerPopup.editor.discardRequested && plannerPopup.editor.fieldVisibility[modelData.key]
                    Layout.fillWidth: true
                    spacing: Theme.spaceTiny
                    SectionHeader {
                        Layout.fillWidth: true
                        description: field.modelData.label
                    }
                    AppTextField {
                        Layout.fillWidth: true
                        objectName: "plannerField_" + field.modelData.key
                        visible: field.modelData.options.length === 0 && !field.modelData.multiline && field.modelData.key !== "weekdays"
                        text: field.modelData.displayValue
                        hasError: !!plannerPopup.editor.fieldErrors[field.modelData.key]
                        errorText: plannerPopup.editor.fieldErrors[field.modelData.key] || ""
                        readOnly: !plannerPopup.editor.editable
                        Accessible.name: field.modelData.label
                        inputMethodHints: field.modelData.dateField ? Qt.ImhDigitsOnly : Qt.ImhNone
                        placeholderText: field.modelData.dateField ? "ДД.ММ.ГГГГ или цифры без точек" : ""
                        Connections {
                            target: plannerPopup.editor
                            function onValidationFailed(key) {
                                if (key !== field.modelData.key) return;
                                Qt.callLater(function() {
                                    const position = field.mapToItem(contents, 0, 0);
                                    scroll.contentItem.contentY = Math.max(0, position.y - Theme.spaceSmall);
                                });
                            }
                        }
                        onTextEdited: plannerPopup.editor.setField(field.modelData.key, text)
                    }
                    AppButton {
                        visible: field.modelData.dateField
                        Layout.fillWidth: true
                        text: "Выбрать дату"
                        tone: "secondary"
                        enabled: plannerPopup.editor.editable
                        objectName: "pickDate_" + field.modelData.key
                        onClicked: { Qt.inputMethod.hide(); plannerPopup.editor.openDatePicker(field.modelData.key); }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceTiny
                        visible: field.modelData.key === "weekdays"
                        Repeater {
                            model: ["Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"]
                            AppButton {
                                required property string modelData
                                required property int index
                                Layout.fillWidth: true
                                Layout.preferredWidth: 0
                                Layout.minimumWidth: 0
                                padding: Theme.spaceTiny
                                text: modelData
                                tone: (Number(field.modelData.value) & (1 << index)) !== 0 ? "primary" : "secondary"
                                enabled: plannerPopup.editor.editable
                                onClicked: plannerPopup.editor.toggleWeekday(index)
                            }
                        }
                    }
                    AppTextArea {
                        Layout.fillWidth: true
                        visible: field.modelData.multiline
                        text: field.modelData.value
                        readOnly: !plannerPopup.editor.editable
                        Accessible.name: field.modelData.label
                        onTextChanged: {
                            if (visible)
                                plannerPopup.editor.setField(field.modelData.key, text);
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: (field.modelData.multiline || field.modelData.key === "weekdays") && !!plannerPopup.editor.fieldErrors[field.modelData.key]
                        text: plannerPopup.editor.fieldErrors[field.modelData.key] || ""
                        color: Theme.danger
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.Wrap
                    }
                    AppComboBox {
                        id: choice
                        Layout.fillWidth: true
                        implicitHeight: Theme.controlHeight
                        hoverEnabled: true
                        objectName: "plannerChoice_" + field.modelData.key
                        visible: field.modelData.options.length > 0
                        model: field.modelData.options
                        currentIndex: field.modelData.optionIndex
                        enabled: plannerPopup.editor.editable
                        Accessible.name: field.modelData.label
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
                        palette.disabled.buttonText: Theme.disabledText
                        palette.disabled.text: Theme.disabledText
                        background: Rectangle {
                            radius: Theme.radiusControl
                            color: !choice.enabled ? Theme.disabledSurface : choice.down ? Theme.pressed : choice.hovered ? Theme.hover : Theme.raised
                            border.width: Theme.borderWidth
                            border.color: choice.visualFocus ? Theme.accent : Theme.border
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: -Theme.spaceTiny
                                visible: choice.visualFocus
                                radius: Theme.radiusControl + Theme.spaceTiny
                                color: "transparent"
                                border.width: Theme.focusWidth
                                border.color: Theme.focusBorder
                            }
                        }
                        onActivated: function (index) {
                            plannerPopup.editor.setChoice(field.modelData.key, index);
                        }
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: plannerPopup.editor.warningText.length > 0
                text: plannerPopup.editor.warningText
                color: Theme.warning
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                wrapMode: Text.Wrap
            }
            ErrorBanner {
                Layout.fillWidth: true
                message: plannerPopup.editor.errorText
            }
            SectionHeader {
                Layout.fillWidth: true
                visible: plannerPopup.editor.pending
                description: "Ждём подтверждения сервера…"
            }
            SurfaceCard {
                objectName: "discardConfirmation"
                Layout.fillWidth: true
                visible: plannerPopup.editor.discardRequested
                ColumnLayout {
                    width: parent.width
                    spacing: Theme.spaceSmall
                    SectionHeader {
                        Layout.fillWidth: true
                        title: "Отбросить изменения?"
                        description: "Введённые данные не будут сохранены."
                    }
                    AppButton {
                        objectName: "keepEditingButton"
                        Layout.fillWidth: true
                        text: "Продолжить"
                        onClicked: plannerPopup.editor.keepEditing()
                    }
                    AppButton {
                        objectName: "discardChangesButton"
                        Layout.fillWidth: true
                        text: "Отбросить изменения"
                        tone: "danger"
                        onClicked: plannerPopup.editor.discardChanges()
                    }
                }
            }
            RowLayout {
                visible: !plannerPopup.editor.discardRequested
                AppButton {
                    objectName: "plannerSubmitButton"
                    text: plannerPopup.editor.destructive ? "Удалить" : "Подтвердить"
                    tone: plannerPopup.editor.destructive ? "danger" : "primary"
                    enabled: plannerPopup.editor.canSubmit
                    onClicked: plannerPopup.editor.submit()
                }
                AppButton {
                    objectName: "plannerCancelButton"
                    text: "Отмена"
                    tone: "secondary"
                    enabled: !plannerPopup.editor.pending
                    onClicked: plannerPopup.editor.requestCancel(plannerPopup.confirmDiscard)
                }
            }
        }
    }
    DatePickerPopup {
        dateModel: plannerPopup.editor.datePicker
        safeTop: plannerPopup.safeTop
        safeBottom: plannerPopup.safeBottom
        safeLeft: plannerPopup.safeLeft
        safeRight: plannerPopup.safeRight
    }

}
