import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts

Controls.ScrollView {
    id: root
    required property var sport
    readonly property var editor: sport.journal.programEditor
    property bool confirmSessionRemoval: false
    contentWidth: availableWidth
    clip: true
    function focusTarget(name) {
        function findItem(item) {
            if (item.objectName === name) return item;
            for (var index = 0; index < item.children.length; ++index) {
                var found = findItem(item.children[index]);
                if (found) return found;
            }
            return null;
        }
        var target = findItem(root.contentItem);
        if (!target) return;
        for (var ancestor = target.parent; ancestor; ancestor = ancestor.parent) {
            if (ancestor.detailsExpanded !== undefined && /\/(height|distance|amplitude|conditionNote)$/.test(name)) ancestor.detailsExpanded = true;
        }
        var context = target;
        for (var parent = target.parent; parent; parent = parent.parent) {
            if (parent.objectName.indexOf("sportProgramSet_") === 0 || parent.objectName.indexOf("sportProgramItem_") === 0) {
                context = parent;
                break;
            }
        }
        Qt.callLater(function() {
            target.forceActiveFocus();
            var flick = root.contentItem;
            var position = context.mapToItem(flick.contentItem, 0, 0);
            flick.contentY = Math.max(0, Math.min(Math.max(0, flick.contentHeight - flick.height), position.y - Theme.controlHeight));
        });
    }
    Connections {
        target: root.editor
        function onOpened() { root.confirmSessionRemoval = false; Qt.callLater(function() { root.contentItem.contentY = 0; }); }
        function onChanged() { root.confirmSessionRemoval = false; }
        function onFocusRequested(name) { Qt.callLater(function() { root.focusTarget(name); }); }
    }
    ColumnLayout {
        width: root.availableWidth
        x: (root.availableWidth - width) / 2
        spacing: Theme.spaceMedium
        SectionHeader { Layout.fillWidth: true; title: "Своя программа"; description: root.editor.status }
        SectionHeader { Layout.fillWidth: true; title: "Подготовка"; description: root.editor.preparation }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.spaceSmall
            AppButton { text: "К программам"; objectName: "sportCloseProgram"; onClicked: root.editor.close() }
            AppButton { text: "Сохранить программу"; tone: "primary"; objectName: "sportSaveProgram"; onClicked: root.editor.save() }
            AppButton { text: "Что заполнить"; visible: !root.editor.ready; tone: "secondary"; onClicked: root.editor.focusFirstIssue() }
        }
        Repeater {
            model: root.editor.fields
            SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root }
        }
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.controlHeight + Theme.spaceSmall
            contentWidth: sessionRow.implicitWidth
            clip: true
            RowLayout {
                id: sessionRow
                Repeater {
                    model: root.editor.sessions
                    AppButton {
                        required property var modelData
                        text: modelData.title || "Занятие без названия"
                        tone: root.editor.sessionIndex === modelData.index ? "primary" : "secondary"
                        onClicked: root.editor.selectSession(modelData.index)
                    }
                }
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: Theme.spaceSmall
            AppButton { text: "Добавить занятие"; objectName: "sportProgramAddSession"; onClicked: root.editor.requestSession() }
            AppButton { text: "Порядок и удаление"; tone: "secondary"; onClicked: sessionActions.visible = !sessionActions.visible }
        }
        Flow {
            id: sessionActions
            visible: false
            Layout.fillWidth: true
            spacing: Theme.spaceSmall
            AppButton { text: "Занятие выше"; tone: "secondary"; onClicked: root.editor.moveSession(-1) }
            AppButton { text: "Занятие ниже"; tone: "secondary"; onClicked: root.editor.moveSession(1) }
            AppButton { text: "Убрать занятие"; objectName: "sportRequestRemoveSession"; tone: "secondary"; onClicked: root.confirmSessionRemoval = true }
            AppButton { text: "Повторить запись черновика"; tone: "secondary"; onClicked: root.editor.retry() }
        }
        ColumnLayout {
            visible: root.confirmSessionRemoval
            Layout.fillWidth: true
            SectionHeader { Layout.fillWidth: true; title: "Убрать занятие целиком?"; description: root.editor.sessions.length ? root.editor.sessions[root.editor.sessionIndex].title + " · упражнений: " + root.editor.items.length + ". Введённые подходы будут убраны из черновика." : "" }
            Flow {
                Layout.fillWidth: true
                spacing: Theme.spaceSmall
                AppButton { text: "Оставить занятие"; objectName: "sportCancelRemoveSession"; tone: "secondary"; onClicked: root.confirmSessionRemoval = false }
                AppButton { text: "Да, убрать занятие"; objectName: "sportConfirmRemoveSession"; onClicked: { root.confirmSessionRemoval = false; root.editor.removeSession(); } }
            }
        }
        Repeater {
            model: root.editor.items
            SurfaceCard {
                id: itemCard
                required property var modelData
                objectName: "sportProgramItem_" + modelData.identifier
                property bool detailsExpanded: false
                Layout.fillWidth: true
                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.spaceMedium
                    SectionHeader { Layout.fillWidth: true; title: itemCard.modelData.title }
                    SectionHeader { Layout.fillWidth: true; visible: root.editor.validationIssue.target === itemCard.objectName; description: root.editor.validationIssue.message || "" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSmall
                        AppButton { text: "Техника"; onClicked: root.editor.showTechnique(itemCard.modelData.identifier) }
                        AppButton { text: "Условия и порядок"; tone: "secondary"; onClicked: itemCard.detailsExpanded = !itemCard.detailsExpanded }
                    }
                    ColumnLayout {
                        visible: itemCard.detailsExpanded
                        Layout.fillWidth: true
                        Repeater {
                            model: itemCard.modelData.conditions
                            SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: Theme.spaceSmall
                            AppButton { text: "Выше"; tone: "secondary"; onClicked: root.editor.moveItem(itemCard.modelData.identifier, -1) }
                            AppButton { text: "Ниже"; tone: "secondary"; onClicked: root.editor.moveItem(itemCard.modelData.identifier, 1) }
                            AppButton { text: "Убрать упражнение"; tone: "secondary"; onClicked: root.editor.removeItem(itemCard.modelData.identifier) }
                        }
                    }
                    Repeater {
                        model: itemCard.modelData.sets
                        ColumnLayout {
                            id: setRow
                            required property var modelData
                            objectName: "sportProgramSet_" + modelData.identifier
                            property bool extrasVisible: false
                            Layout.fillWidth: true
                            SectionHeader { Layout.fillWidth: true; title: itemCard.modelData.title + " · подход"; description: setRow.modelData.side }
                            GridLayout {
                                Layout.fillWidth: true
                                columns: root.availableWidth >= Theme.formWidth ? 3 : 2
                                Repeater {
                                    model: setRow.modelData.fields
                                    SportFormField { required property var modelData; visible: !modelData.readOnly && (!modelData.optionalLoad || setRow.extrasVisible || !!modelData.value); field: modelData; editor: root.editor; viewport: root }
                                }
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Theme.spaceSmall
                                AppButton { visible: setRow.modelData.bodyweight; text: "Отягощение / противовес"; tone: "secondary"; onClicked: setRow.extrasVisible = !setRow.extrasVisible }
                                AppButton { text: "Повторить подход"; tone: "secondary"; onClicked: root.editor.requestRepeatSet(itemCard.modelData.identifier, setRow.modelData.identifier, false) }
                                AppButton { visible: setRow.modelData.hasOtherSide; text: "Добавить другую сторону"; tone: "secondary"; onClicked: root.editor.requestRepeatSet(itemCard.modelData.identifier, setRow.modelData.identifier, true) }
                                AppButton { text: "Убрать подход"; tone: "secondary"; onClicked: root.editor.removeSet(itemCard.modelData.identifier, setRow.modelData.identifier) }
                            }
                        }
                    }
                    AppButton { text: "Добавить подход"; objectName: "sportProgramAddSet_" + itemCard.modelData.identifier; onClicked: root.editor.requestSet(itemCard.modelData.identifier) }
                }
            }
        }
        AppButton { text: "Сохранить программу"; onClicked: root.editor.save() }
        SectionHeader { Layout.fillWidth: true; title: "Добавить упражнение"; description: "Повторения и вес задаёте вы. Пустые поля сохраняются в черновике." }
        AppTextField {
            Layout.fillWidth: true
            objectName: "sportProgramSearch"
            placeholderText: "Найти упражнение"
            text: root.sport.query
            onTextEdited: root.sport.query = text
        }
        AppButton { text: "Все доступные упражнения"; tone: "secondary"; onClicked: root.sport.resetFilters() }
        Repeater {
            model: root.sport.exercises
            AppButton {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.title
                objectName: "sportAddExercise_" + modelData.identifier
                onClicked: root.editor.requestExercise(modelData.identifier)
            }
        }
    }
}
