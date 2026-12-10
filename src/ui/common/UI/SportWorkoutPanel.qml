import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts

Controls.ScrollView {
    id: root
    required property var sport
    property var editor: sport.journal.workoutEditor
    property bool additionVisible: false
    property int currentItem: 0
    readonly property bool preview: editor.preview
    property bool timeExpanded: false
    property bool wellbeingExpanded: false
    property bool absenceExpanded: false
    function selectItem(identifier) {
        for (var index = 0; index < editor.items.length; ++index) {
            if (editor.items[index].identifier === identifier) { currentItem = index; break; }
        }
        contentItem.contentY = 0;
    }
    function focusSet(itemIdentifier, setIdentifier) {
        selectItem(itemIdentifier);
        Qt.callLater(function() {
            function find(item) {
                if (item.objectName === "sportSet_" + setIdentifier) return item;
                for (var index = 0; index < item.children.length; ++index) {
                    var found = find(item.children[index]);
                    if (found) return found;
                }
                return null;
            }
            var target = find(root.contentItem);
            if (target) {
                function findInput(item) {
                    if (item.objectName && item.objectName.indexOf("sportField_" + setIdentifier + "/") === 0) return item;
                    for (var index = 0; index < item.children.length; ++index) {
                        var result = findInput(item.children[index]);
                        if (result) return result;
                    }
                    return null;
                }
                var input = findInput(target);
                if (input) input.forceActiveFocus();
                var flick = root.contentItem;
                flick.contentY = Math.max(0, target.mapToItem(flick.contentItem, 0, 0).y - Theme.controlHeight);
            }
        });
    }
    Connections {
        target: root.editor
        function onFocusRequested(itemIdentifier, setIdentifier) { root.focusSet(itemIdentifier, setIdentifier); }
        function onItemSelected(identifier) { root.selectItem(identifier); }
        function onTimeChanged() { if (root.editor.timeSummary.unresolved === 0) root.absenceExpanded = false; }
    }
    readonly property string workoutIdentifier: root.editor.workoutIdentifier
    onWorkoutIdentifierChanged: {
        root.editor.returnToSets();
        currentItem = 0;
        additionVisible = false;
        wellbeingExpanded = false;
        if (contentItem) contentItem.contentY = 0;
    }
    onPreviewChanged: if (contentItem) contentItem.contentY = 0;
    contentWidth: availableWidth
    clip: true
    objectName: "sportWorkoutScroll"
    ColumnLayout {
        width: root.availableWidth
        x: (root.availableWidth - width) / 2
        spacing: Theme.spaceMedium
        SectionHeader { Layout.fillWidth: true; title: root.editor.title + " · " + root.editor.timeSummary.active + " без пауз" + (root.editor.active && root.editor.timeSummary.paused ? " · пауза" : ""); description: root.editor.status }
        SectionHeader { Layout.fillWidth: true; visible: root.sport.journal.errorText.length > 0; description: root.sport.journal.errorText }
        SurfaceCard {
            objectName: "sportCorrectionDiscardPrompt"
            visible: root.editor.discardRequested
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                spacing: Theme.spaceSmall
                SectionHeader { Layout.fillWidth: true; title: "Отменить несохранённые исправления?"; description: "Сохранённый результат останется прежним." }
                AppButton { text: "Продолжить исправление"; onClicked: root.editor.keepEditing() }
                AppButton { text: "Отменить исправления"; objectName: "sportDiscardCorrectionConfirm"; tone: "secondary"; onClicked: root.editor.discardCorrection() }
            }
        }
        AppButton { visible: root.preview && root.editor.editing; text: "Вернуться к подходам"; tone: "secondary"; onClicked: { root.editor.returnToSets(); root.contentItem.contentY = 0; } }
        Flow {
            visible: root.editor.hasStorageError || root.editor.correcting || !root.editor.editing
            Layout.fillWidth: true
            spacing: Theme.spaceSmall
            AppButton { visible: root.editor.editing && root.editor.hasStorageError; text: "Повторить запись"; tone: "secondary"; onClicked: root.editor.retry() }
            AppButton { visible: root.editor.correcting; text: "Отменить исправления"; tone: "secondary"; onClicked: root.editor.requestDiscard() }
            AppButton { visible: !root.editor.editing; text: "Исправить результат"; onClicked: { root.editor.returnToSets(); root.editor.beginCorrection(); } }
        }
        RowLayout {
            Layout.fillWidth: true
            AppButton { text: "Назад"; tone: "secondary"; objectName: "sportCloseWorkout"; onClicked: root.editor.goBack() }
            AppButton { visible: root.editor.active; text: root.editor.timeSummary.paused ? "Продолжить" : "Пауза"; objectName: "sportPauseWorkout"; tone: "secondary"; onClicked: root.editor.pauseOrResume() }
            AppButton { text: "Время"; tone: "secondary"; onClicked: root.timeExpanded = !root.timeExpanded }
        }
        SurfaceCard {
            visible: root.timeExpanded || root.editor.timeSummary.warning
            Layout.fillWidth: true
            ColumnLayout {
                anchors.fill: parent
                spacing: Theme.spaceSmall
                SectionHeader {
                    Layout.fillWidth: true
                    title: "Общее время: " + root.editor.timeSummary.total
                    description: "Без пауз: " + root.editor.timeSummary.active + " · Ручная длительность: " + root.editor.timeSummary.corrected
                }
                SectionHeader {
                    visible: root.editor.timeSummary.warning
                    Layout.fillWidth: true
                    description: "Часы изменились или длительность недостоверна. Проверьте интервалы и при необходимости укажите итоговую длительность вручную."
                }
            }
        }
        SectionHeader { Layout.fillWidth: true; visible: (root.preview || !root.editor.editing) && root.editor.restrictionsSnapshot.length > 0; title: "Ограничения на момент начала"; description: root.editor.restrictionsSnapshot }
        AppButton {
            visible: root.editor.timeSummary.unresolved > 0
            objectName: "sportAbsencesToggle"
            text: "Учёт отсутствия: " + root.editor.timeSummary.unresolved + " · " + (root.absenceExpanded ? "свернуть" : "разобрать")
            tone: "secondary"
            onClicked: root.absenceExpanded = !root.absenceExpanded
        }
        Repeater {
            model: root.editor.absences
            SurfaceCard {
                id: gap
                required property var modelData
                objectName: "sportAbsence_" + modelData.identifier
                property bool detailsVisible: !modelData.resolved
                Layout.fillWidth: true
                visible: (!modelData.resolved && root.absenceExpanded) || root.timeExpanded
                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.spaceSmall
                    SectionHeader { Layout.fillWidth: true; title: gap.modelData.title; description: gap.modelData.summary }
                    AppButton { visible: root.editor.active && gap.modelData.resolved; text: "Изменить учёт интервала"; tone: "secondary"; onClicked: gap.detailsVisible = !gap.detailsVisible }
                    SportFormField { visible: root.editor.active && gap.detailsVisible; field: gap.modelData.field; editor: root.editor; viewport: root }
                    Flow {
                        visible: root.editor.active && gap.detailsVisible
                        Layout.fillWidth: true
                        spacing: Theme.spaceSmall
                        AppButton { text: "Считать активностью"; tone: "secondary"; onClicked: root.editor.resolveAbsence(gap.modelData.identifier, "activity") }
                        AppButton { text: "Считать паузой"; tone: "secondary"; onClicked: root.editor.resolveAbsence(gap.modelData.identifier, "pause") }
                        AppButton { text: "Указать длительность вручную"; tone: "secondary"; onClicked: root.editor.resolveAbsence(gap.modelData.identifier, "manual") }
                    }
                }
            }
        }
        SportFilterBox {
            Layout.fillWidth: true
            visible: root.editor.editing && !root.preview && root.editor.items.length > 1
            model: root.editor.items
            textRole: "title"
            valueRole: "identifier"
            currentIndex: Math.min(root.currentItem, root.editor.items.length - 1)
            Accessible.name: "Текущее упражнение"
            objectName: "sportCurrentExercise"
            onActivated: { root.currentItem = currentIndex; root.contentItem.contentY = 0; }
        }
        Repeater {
            model: root.editor.items
            SurfaceCard {
                id: exerciseCard
                required property var modelData
                required property int index
                property bool replacementVisible: false
                property bool actionsVisible: false
                property bool conditionsVisible: false
                Layout.fillWidth: true
                visible: root.preview || !root.editor.editing || index === Math.min(root.currentItem, root.editor.items.length - 1)
                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.spaceMedium
                    SectionHeader {
                        Layout.fillWidth: true
                        title: exerciseCard.modelData.title + (exerciseCard.modelData.replacement ? " · замена" : "")
                        description: root.editor.editing && !root.preview ? "Упражнение " + (exerciseCard.index + 1) + " из " + root.editor.items.length : ""
                    }
                    Flow {
                        visible: !root.preview
                        Layout.fillWidth: true
                        spacing: Theme.spaceSmall
                        AppButton { text: "Техника"; tone: "secondary"; onClicked: root.editor.showTechnique(exerciseCard.modelData.identifier) }
                        AppButton { text: "Условия"; tone: "secondary"; onClicked: exerciseCard.conditionsVisible = !exerciseCard.conditionsVisible }
                        AppButton { visible: root.editor.editing; text: "Ещё"; tone: "secondary"; onClicked: exerciseCard.actionsVisible = !exerciseCard.actionsVisible }
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: !root.preview && exerciseCard.actionsVisible && root.editor.editing
                        spacing: Theme.spaceSmall
                        AppButton { visible: root.editor.editing; text: "Пропустить оставшееся"; tone: "secondary"; onClicked: root.editor.skipExercise(exerciseCard.modelData.identifier) }
                        AppButton { visible: root.editor.editing; text: "Выбрать замену"; tone: "secondary"; onClicked: exerciseCard.replacementVisible = !exerciseCard.replacementVisible }
                        AppButton { visible: root.editor.correcting; text: "Убрать результат упражнения"; tone: "secondary"; onClicked: root.editor.removeItem(exerciseCard.modelData.identifier) }
                    }
                    ColumnLayout {
                        visible: !root.preview && exerciseCard.replacementVisible && root.editor.editing
                        Layout.fillWidth: true
                        SectionHeader { Layout.fillWidth: true; description: "Задайте план замены и выберите упражнение. Вес не переносится, фактические значения задаёте вы." }
                        Repeater {
                            model: exerciseCard.modelData.replacementFields
                            SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root }
                        }
                        AppButton { text: "Все доступные упражнения"; tone: "secondary"; onClicked: root.sport.resetFilters() }
                        Repeater {
                            model: root.sport.exercises
                            AppButton {
                                required property var modelData
                                Layout.fillWidth: true
                                text: modelData.title
                                tone: "secondary"
                                onClicked: root.editor.requestReplacement(exerciseCard.modelData.identifier, modelData.identifier)
                            }
                        }
                    }
                    ColumnLayout {
                        visible: !root.preview && exerciseCard.conditionsVisible
                        Layout.fillWidth: true
                        Repeater {
                            model: exerciseCard.modelData.conditions
                            SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root; readOnly: !root.editor.editing }
                        }
                    }
                    ColumnLayout {
                        visible: root.editor.active && !root.preview
                        Layout.fillWidth: true
                        Repeater {
                            model: {
                                var hints = []; var seen = {};
                                for (var index = 0; index < exerciseCard.modelData.sets.length; ++index) {
                                    var hint = root.editor.previousResults[exerciseCard.modelData.sets[index].identifier];
                                    if (hint && !seen[hint.text]) { hints.push(hint); seen[hint.text] = true; }
                                }
                                return hints;
                            }
                            ColumnLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                SectionHeader { Layout.fillWidth: true; description: parent.modelData.text }
                                AppButton { visible: !!parent.modelData.workoutId; text: "Прошлое занятие"; tone: "secondary"; onClicked: root.sport.journal.openPreviousWorkout(parent.modelData.workoutId) }
                            }
                        }
                    }
                    Repeater {
                        model: exerciseCard.modelData.sets
                        GridLayout {
                            id: setCard
                            required property var modelData
                            property bool extrasVisible: modelData.extraLoadPresent
                            property bool actionsVisible: false
                            property bool inputExpanded: false
                            readonly property bool editingInput: modelData.state !== "Выполнен" || modified || inputExpanded
                            columns: root.availableWidth >= Theme.formWidth ? 3 : 1
                            objectName: "sportSet_" + modelData.identifier
                            readonly property var feedback: root.editor.setFeedback[modelData.identifier] || {}
                            readonly property bool modified: !!feedback.modified
                            Layout.fillWidth: true
                            rowSpacing: Theme.spaceSmall
                            columnSpacing: Theme.spaceSmall
                            SectionHeader {
                                Layout.fillWidth: true
                                Layout.columnSpan: setCard.columns
                                title: "Подход " + setCard.modelData.index + " · " + setCard.modelData.side
                                description: setCard.modelData.plan + "\nФакт: " + setCard.modelData.fact
                            }
                            GridLayout {
                                visible: !root.preview && root.editor.editing && setCard.editingInput
                                Layout.fillWidth: true
                                Layout.columnSpan: setCard.columns > 1 ? 2 : 1
                                columns: root.availableWidth >= Theme.formWidth ? 3 : 2
                                columnSpacing: Theme.spaceSmall
                                rowSpacing: Theme.spaceSmall
                                Repeater {
                                    model: root.editor.editing ? setCard.modelData.fields : []
                                    SportFormField {
                                        required property var modelData
                                        Layout.minimumWidth: 0
                                        visible: (!modelData.optionalLoad || setCard.extrasVisible) && !modelData.readOnly
                                        field: modelData
                                        editor: root.editor
                                        viewport: root
                                        onSubmitted: root.editor.recordSet(exerciseCard.modelData.identifier, setCard.modelData.identifier)
                                    }
                                }
                            }
                            AppButton { Layout.columnSpan: setCard.columns; visible: !root.preview && root.editor.editing && setCard.editingInput && setCard.modelData.bodyweight; text: "Отягощение / противовес"; tone: "secondary"; onClicked: setCard.extrasVisible = !setCard.extrasVisible }
                            SectionHeader { Layout.fillWidth: true; Layout.columnSpan: setCard.columns; visible: !root.preview && (setCard.modified || !!setCard.feedback.error); description: setCard.feedback.error || "Числа изменены — примените их перед итогами" }
                            Flow {
                                visible: !root.preview && root.editor.editing
                                Layout.fillWidth: true
                                spacing: Theme.spaceSmall
                                AppButton { visible: setCard.editingInput; text: setCard.modified ? "Применить изменения" : setCard.modelData.state === "Выполнен" ? "Подтверждён ✓" : "Выполнен"; onClicked: root.editor.recordSet(exerciseCard.modelData.identifier, setCard.modelData.identifier) }
                                AppButton { visible: !setCard.editingInput; text: "Изменить"; tone: "secondary"; onClicked: setCard.inputExpanded = true }
                                AppButton { text: "Ещё"; tone: "secondary"; onClicked: setCard.actionsVisible = !setCard.actionsVisible }
                            }
                            Flow {
                                visible: !root.preview && root.editor.editing && setCard.actionsVisible
                                Layout.fillWidth: true
                                Layout.columnSpan: setCard.columns
                                spacing: Theme.spaceSmall
                                AppButton { text: "Взять значения плана"; tone: "secondary"; onClicked: root.editor.usePlan(exerciseCard.modelData.identifier, setCard.modelData.identifier) }
                                AppButton { text: "Пропустить"; tone: "secondary"; onClicked: root.editor.skipSet(exerciseCard.modelData.identifier, setCard.modelData.identifier) }
                                AppButton { text: "Снять отметку"; tone: "secondary"; onClicked: root.editor.resetSet(exerciseCard.modelData.identifier, setCard.modelData.identifier) }
                                AppButton { visible: root.editor.correcting; text: "Убрать подход"; tone: "secondary"; onClicked: root.editor.removeSet(exerciseCard.modelData.identifier, setCard.modelData.identifier) }
                            }
                        }
                    }
                    AppButton { visible: !root.preview && root.editor.editing; text: "Добавить подход"; tone: "secondary"; onClicked: root.editor.requestSet(exerciseCard.modelData.identifier) }

                }
            }
        }
        RowLayout {
            visible: !root.preview && root.editor.editing && root.editor.items.length > 1
            Layout.fillWidth: true
            AppButton { Layout.fillWidth: true; text: "Предыдущее"; tone: "secondary"; enabled: root.currentItem > 0; onClicked: { root.currentItem--; root.contentItem.contentY = 0; } }
            AppButton { Layout.fillWidth: true; text: "Следующее"; enabled: root.currentItem < root.editor.items.length - 1; onClicked: { root.currentItem++; root.contentItem.contentY = 0; } }
        }
        AppButton { visible: !root.preview && root.editor.editing; text: "Добавить упражнение"; tone: "secondary"; onClicked: root.additionVisible = !root.additionVisible }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !root.preview && root.editor.editing && (root.additionVisible || root.editor.items.length === 0)
            SectionHeader { Layout.fillWidth: true; title: "Дополнительное упражнение"; description: "Задайте план и выберите упражнение. Вес не назначается автоматически." }
            Repeater {
                model: root.editor.additionFields
                SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root }
            }
            AppTextField { Layout.fillWidth: true; placeholderText: "Найти упражнение"; text: root.sport.query; onTextEdited: root.sport.query = text }
            AppButton { text: "Все доступные упражнения"; tone: "secondary"; onClicked: root.sport.resetFilters() }
            Repeater {
                model: parent.visible ? root.sport.exercises : []
                AppButton { required property var modelData; Layout.fillWidth: true; text: modelData.title; tone: "secondary"; onClicked: { root.editor.requestAdditionalExercise(modelData.identifier); root.additionVisible = false; } }
            }
        }
        AppButton { text: "Самочувствие и заметки"; tone: "secondary"; onClicked: root.wellbeingExpanded = !root.wellbeingExpanded }
        SectionHeader { visible: root.wellbeingExpanded; Layout.fillWidth: true; title: "Самочувствие"; description: "Необязательно. Не назначает нагрузку." }
        Repeater {
            model: root.editor.wellbeing
            SurfaceCard {
                id: wellbeingCard
                required property var modelData
                Layout.fillWidth: true
                visible: root.wellbeingExpanded
                ColumnLayout {
                    anchors.fill: parent
                    spacing: Theme.spaceSmall
                    SectionHeader { Layout.fillWidth: true; title: wellbeingCard.modelData.title }
                    Repeater {
                        model: wellbeingCard.modelData.fields
                        SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root; readOnly: !root.editor.editing }
                    }
                    SectionHeader { Layout.fillWidth: true; title: "Области боли (можно несколько)"; description: wellbeingCard.modelData.areaSummary }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSmall
                        visible: root.editor.editing
                        Repeater {
                            model: wellbeingCard.modelData.areas
                            AppButton {
                                required property var modelData
                                text: modelData.title
                                tone: modelData.selected ? "primary" : "secondary"
                                enabled: root.editor.editing
                                onClicked: root.editor.toggleArea(wellbeingCard.modelData.prefix, modelData.key)
                            }
                        }
                    }
                    SectionHeader { Layout.fillWidth: true; title: "Новая боль"; description: wellbeingCard.modelData.newPainSummary }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSmall
                        visible: root.editor.editing
                        Repeater {
                            model: [{key:"",title:"Не указано"},{key:"yes",title:"Да"},{key:"no",title:"Нет"}]
                            AppButton {
                                required property var modelData
                                text: modelData.title
                                tone: wellbeingCard.modelData.newPain === modelData.key ? "primary" : "secondary"
                                enabled: root.editor.editing
                                onClicked: root.editor.setField(wellbeingCard.modelData.prefix + "/newPain", modelData.key)
                            }
                        }
                    }
                }
            }
        }
        Repeater {
            model: root.preview || !root.editor.editing || root.wellbeingExpanded ? root.editor.fields : []
            SportFormField { required property var modelData; field: modelData; editor: root.editor; viewport: root; readOnly: !root.editor.editing }
        }
        SectionHeader { visible: root.editor.editing; Layout.fillWidth: true; description: "Перед сохранением проверьте дату, факт подходов и длительность. Неотмеченные подходы нужно выполнить или явно пропустить." }
        SectionHeader { visible: root.editor.editing; Layout.fillWidth: true; description: root.editor.status }
        AppButton {
            visible: root.editor.editing
            Layout.fillWidth: true
            objectName: "sportFinishWorkout"
            text: root.preview ? (root.editor.correcting ? "Сохранить исправление" : "Сохранить занятие") : "К итогам"
            onClicked: {
                if (root.preview) {
                    root.editor.finish();
                    if (!root.editor.editing) root.editor.returnToSets();
                }
                else {
                    if (root.editor.timeSummary.unresolved > 0) { root.absenceExpanded = true; root.contentItem.contentY = 0; }
                    if (root.editor.preparePreview()) root.contentItem.contentY = 0;
                }
            }
        }
        AppButton { visible: root.preview && root.editor.editing; Layout.fillWidth: true; text: "Вернуться к подходам"; tone: "secondary"; onClicked: { root.editor.returnToSets(); root.contentItem.contentY = 0; } }

    }
}
