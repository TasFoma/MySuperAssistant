import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Layouts
import Msa.Ui.Common 1.0

Item {
    id: root
    required property var sport
    readonly property bool wide: width >= Theme.cardWidth * 2 + Theme.spaceLarge
    property bool filtersExpanded: false
    property bool restrictionsExpanded: false
    readonly property var details: sport.selected
    readonly property string selectedIdentifier: details.identifier || ""
    readonly property var storageEditor: sport.journal.resultEditor.visible ? sport.journal.resultEditor : sport.journal.workoutEditor
    onSelectedIdentifierChanged: Qt.callLater(function() {
        if (detailScroll.contentItem) detailScroll.contentItem.contentY = 0;
    })
    objectName: "sportLibraryPanel"
    SportWorkoutPanel {
        anchors.fill: parent
        anchors.topMargin: storageIssue.visible ? storageIssue.implicitHeight + Theme.spaceSmall : 0
        sport: root.sport
        editor: root.sport.journal.resultEditor
        visible: root.sport.journal.resultEditor.visible && !root.sport.hasSelection
    }
    SportWorkoutPanel {
        anchors.fill: parent
        anchors.topMargin: storageIssue.visible ? storageIssue.implicitHeight + Theme.spaceSmall : 0
        sport: root.sport
        visible: root.sport.journal.workoutEditor.visible && !root.sport.hasSelection
    }
    SportProgramPanel {
        anchors.fill: parent
        sport: root.sport
        visible: root.sport.journal.programEditor.active && !root.sport.hasSelection
    }
    ErrorBanner {
        id: storageIssue
        objectName: "sportStorageIssue"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !root.sport.hasSelection && root.storageEditor.visible && root.storageEditor.hasStorageError
        message: root.storageEditor.status
        actionText: root.storageEditor.editing ? "Повторить запись" : ""
        actionEnabled: root.storageEditor.editing
        onActionRequested: root.storageEditor.retry()
    }
    ColumnLayout {
        visible: (!root.sport.journal.programEditor.active && !root.sport.journal.workoutEditor.visible && !root.sport.journal.resultEditor.visible) || root.sport.hasSelection
        anchors.fill: parent
        spacing: Theme.spaceMedium
        SectionHeader {
            Layout.fillWidth: true
            title: root.sport.hasSelection ? "Упражнение" : "Спорт"
            description: "На этом устройстве · без синхронизации"
        }
        AppButton {
            visible: (root.sport.journal.programEditor.active || root.sport.journal.workoutEditor.visible || root.sport.journal.resultEditor.visible) && root.sport.hasSelection
            text: root.sport.journal.programEditor.active ? "К программе" : "К занятию"
            onClicked: root.sport.clearSelection()
        }
        AppButton {
            visible: root.sport.section !== "overview" && root.sport.journal.workoutEditor.active && !root.sport.journal.workoutEditor.visible && !root.sport.hasSelection
            Layout.fillWidth: true
            text: "Продолжить занятие"
            objectName: "sportResumeWorkout"
            onClicked: root.sport.journal.workoutEditor.resume()
        }
        ErrorBanner {
            Layout.fillWidth: true
            message: root.sport.errorText
            actionText: root.sport.migrationRequired ? "Обновить с копией" : "Повторить загрузку"
            actionEnabled: true
            onActionRequested: root.sport.migrationRequired ? root.sport.approveMigration() : root.sport.retry()
        }
        SectionHeader {
            Layout.fillWidth: true
            visible: root.sport.journal.errorText.length > 0
            description: root.sport.journal.errorText
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceTiny
                Repeater {
                    model: root.sport.sections
                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 1
                        leftPadding: Theme.spaceTiny
                        rightPadding: Theme.spaceTiny
                        font.pixelSize: root.wide ? Theme.fontBody : Theme.fontSmall
                        text: modelData.title
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: !parent.enabled ? Theme.disabledText : parent.tone === "primary" ? Theme.accentText : Theme.text
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                        }
                        tone: root.sport.section === modelData.key ? "primary" : "secondary"
                        objectName: "sportSection_" + modelData.key
                        onClicked: root.sport.navigate(modelData.key)
                    }
                }
        }
        Controls.ScrollView {
            id: overview
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.sport.section === "overview"
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: overview.availableWidth
                spacing: Theme.spaceLarge
                SurfaceCard {
                    Layout.fillWidth: true
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.spaceMedium
                        SectionHeader {
                            Layout.fillWidth: true
                            title: root.sport.journal.workoutEditor.active ? root.sport.journal.workoutEditor.title : "Ваше следующее занятие"
                            description: root.sport.journal.workoutEditor.active ? root.sport.journal.workoutEditor.status : "Выберите занятие своей программы. Нагрузка остаётся вашим решением."
                        }
                        AppButton {
                            visible: root.sport.journal.workoutEditor.active
                            Layout.fillWidth: true
                            text: "Продолжить занятие"
                            onClicked: root.sport.journal.workoutEditor.resume()
                        }
                        SectionHeader {
                            Layout.fillWidth: true
                            visible: !root.sport.journal.workoutEditor.active && !!root.sport.journal.overview.latestProgram.identifier
                            title: root.sport.journal.overview.latestProgram.title || ""
                        }
                        Repeater {
                            model: root.sport.journal.workoutEditor.active ? [] : (root.sport.journal.overview.latestProgram.sessions || [])
                            AppButton {
                                required property var modelData
                                Layout.fillWidth: true
                                text: "Начать · " + modelData.title
                                enabled: root.sport.storageReady
                                onClicked: root.sport.journal.startWorkout(root.sport.journal.overview.latestProgram.identifier, modelData.index)
                            }
                        }
                        AppButton {
                            visible: !root.sport.journal.overview.latestProgram.identifier
                            Layout.fillWidth: true
                            text: "Выбрать состав P1 / P3"
                            onClicked: root.sport.openPrograms()
                        }
                        AppButton {
                            visible: !root.sport.journal.overview.latestProgram.identifier
                            Layout.fillWidth: true
                            text: "Создать программу"
                            tone: "secondary"
                            enabled: root.sport.storageReady
                            onClicked: root.sport.journal.createProgram()
                        }
                    }
                }
                SectionHeader {
                    Layout.fillWidth: true
                    title: "Выполнено занятий: " + root.sport.journal.overview.completedCount
                    description: root.sport.journal.overview.periodLabel
                }
                AppButton {
                    Layout.fillWidth: true
                    visible: !!root.sport.journal.overview.latestWorkout.identifier
                    text: "Последнее · " + (root.sport.journal.overview.latestWorkout.title || "")
                    tone: "secondary"
                    onClicked: root.sport.journal.openWorkout(root.sport.journal.overview.latestWorkout.identifier)
                }
                AppButton { text: "Мои программы"; Layout.fillWidth: true; onClicked: root.sport.openPrograms() }
                AppButton { text: "Открыть упражнения"; objectName: "sportOpenExercises"; tone: "secondary"; Layout.fillWidth: true; onClicked: root.sport.openExercises() }
                AppButton { text: "Ограничения и предпочтения"; tone: "secondary"; Layout.fillWidth: true; onClicked: root.restrictionsExpanded = !root.restrictionsExpanded }
                SurfaceCard {
                    visible: root.restrictionsExpanded
                    Layout.fillWidth: true
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: Theme.spaceSmall
                        SectionHeader { Layout.fillWidth: true; title: "Индивидуальные ограничения"; description: "Ваши заметки. Они не используются для автоматического назначения нагрузки." }
                        AppTextArea {
                            Layout.fillWidth: true
                            placeholderText: "Что учитывать во время занятий"
                            text: root.sport.journal.restrictions
                            onTextChanged: if (activeFocus) root.sport.journal.restrictions = text
                        }
                        AppButton { text: "Сохранить ограничения"; tone: "secondary"; enabled: root.sport.storageReady; onClicked: root.sport.journal.saveRestrictions() }
                        SectionHeader { Layout.fillWidth: true; description: root.sport.journal.errorText }
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.sport.section === "programs"
            spacing: Theme.spaceMedium
            RowLayout {
                Layout.fillWidth: true
                visible: root.wide || !root.sport.hasSelection || !root.sport.showExercises
                AppButton {
                    text: "Упражнения"
                    tone: root.sport.showExercises ? "primary" : "secondary"
                    onClicked: root.sport.openExercises()
                }
                AppButton {
                    text: "Мои программы"
                    Accessible.name: "Мои программы"
                    tone: !root.sport.showExercises ? "primary" : "secondary"
                    onClicked: root.sport.openPrograms()
                }
            }
            SportProgramsList {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !root.sport.showExercises
                sport: root.sport
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.sport.showExercises
                spacing: Theme.spaceSmall
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.wide || !root.sport.hasSelection
                    AppTextField {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        placeholderText: "Поиск упражнений"
                        text: root.sport.query
                        objectName: "sportSearch"
                        Accessible.name: "Поиск упражнений"
                        onTextEdited: root.sport.query = text
                    }
                    AppButton {
                        text: "Фильтры"
                        tone: root.filtersExpanded ? "primary" : "secondary"
                        objectName: "sportToggleFilters"
                        onClicked: root.filtersExpanded = !root.filtersExpanded
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.filtersExpanded && !Qt.inputMethod.visible && (root.wide || !root.sport.hasSelection)
                    SportFilterBox {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        model: root.sport.equipmentOptions
                        currentIndex: root.sport.equipmentIndex
                        Accessible.name: "Доступный инвентарь"
                        objectName: "sportEquipmentFilter"
                        onActivated: root.sport.setEquipmentFilter(currentText)
                    }
                    SportFilterBox {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        model: root.sport.muscleOptions
                        currentIndex: root.sport.muscleIndex
                        Accessible.name: "Мышцы"
                        objectName: "sportMuscleFilter"
                        onActivated: root.sport.setMuscleFilter(currentText)
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    visible: root.filtersExpanded && !Qt.inputMethod.visible && (root.wide || !root.sport.hasSelection)
                    Layout.preferredHeight: implicitHeight
                    spacing: Theme.spaceSmall
                    AppButton {
                        text: "Избранное"
                        tone: root.sport.favoritesOnly ? "primary" : "secondary"
                        objectName: "sportFavoritesFilter"
                        onClicked: root.sport.favoritesOnly = !root.sport.favoritesOnly
                    }
                    AppButton {
                        text: "Хочу прогрессировать"
                        tone: root.sport.progressionOnly ? "primary" : "secondary"
                        onClicked: root.sport.progressionOnly = !root.sport.progressionOnly
                    }
                    AppButton {
                        text: "Без выхода на пол"
                        tone: root.sport.noFloor ? "primary" : "secondary"
                        onClicked: root.sport.noFloor = !root.sport.noFloor
                    }
                    AppButton {
                        text: "Без опоры на кисти"
                        tone: root.sport.noPalmSupport ? "primary" : "secondary"
                        onClicked: root.sport.noPalmSupport = !root.sport.noPalmSupport
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spaceLarge
                    Controls.ScrollView {
                        id: listScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: root.wide ? Theme.cardWidth : -1
                        visible: root.wide || !root.sport.hasSelection
                        contentWidth: availableWidth
                        clip: true
                        ColumnLayout {
                            width: listScroll.availableWidth
                            spacing: Theme.spaceMedium
                            Repeater {
                                model: root.sport.exercises
                                SurfaceCard {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    ColumnLayout {
                                        anchors.fill: parent
                                        spacing: Theme.spaceSmall
                                        AppButton {
                                            Layout.fillWidth: true
                                            text: modelData.title
                                            tone: root.details.identifier === modelData.identifier ? "primary" : "secondary"
                                            objectName: "sportExercise_" + modelData.identifier
                                            onClicked: root.sport.selectExercise(modelData.identifier)
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.equipment
                                            color: Theme.secondaryText
                                            font.pixelSize: Theme.fontSmall
                                            font.family: Theme.fontFamily
                                            wrapMode: Text.Wrap
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            visible: text.length > 0
                                            text: modelData.badges
                                            color: Theme.progressAccent
                                            font.pixelSize: Theme.fontSmall
                                            font.family: Theme.fontFamily
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                            }
                            EmptyState {
                                Layout.fillWidth: true
                                visible: root.sport.exercises.length === 0
                                title: "Нет подходящих подготовленных карточек"
                                description: "Измените поиск или фильтры. Непроверенные карточки не показываются как готовые."
                            }
                            AppButton {
                                text: "Сбросить поиск и фильтры"
                                tone: "secondary"
                                onClicked: root.sport.resetFilters()
                            }
                        }
                    }
                    Controls.ScrollView {
                        id: detailScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumWidth: 0
                        visible: root.sport.hasSelection
                        objectName: "sportDetails"
                        contentWidth: availableWidth
                        clip: true
                        ColumnLayout {
                            width: detailScroll.availableWidth
                            spacing: Theme.spaceLarge
                            AppButton {
                                visible: !root.wide
                                text: "К списку упражнений"
                                tone: "secondary"
                                objectName: "sportBackToList"
                                onClicked: root.sport.clearSelection()
                            }
                            SectionHeader {
                                Layout.fillWidth: true
                                title: root.details.title || ""
                                description: root.details.conditions || ""
                            }
                            Flow {
                                Layout.fillWidth: true
                                Layout.preferredHeight: implicitHeight
                                spacing: Theme.spaceSmall
                                AppButton {
                                    text: "Мои результаты"
                                    tone: "secondary"
                                    objectName: "sportExerciseResults"
                                    onClicked: {
                                        const identifier = root.selectedIdentifier;
                                        root.sport.clearSelection();
                                        root.sport.journal.programEditor.close();
                                        root.sport.journal.workoutEditor.close();
                                        root.sport.journal.resultEditor.close();
                                        if (root.sport.journal.programEditor.active || root.sport.journal.workoutEditor.visible || root.sport.journal.resultEditor.visible) return;
                                        root.sport.journal.showExerciseResults(identifier);
                                        root.sport.navigate("history");
                                    }
                                }
                                AppButton {
                                    text: root.details.favorite ? "В избранном" : "В избранное"
                                    enabled: root.sport.storageReady
                                    objectName: "sportFavorite"
                                    onClicked: root.sport.requestFavorite()
                                }
                                AppButton {
                                    text: "Хочу прогрессировать"
                                    tone: root.details.progression ? "primary" : "secondary"
                                    enabled: root.sport.storageReady
                                    objectName: "sportProgression"
                                    onClicked: root.sport.requestProgression()
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: !root.sport.storageReady
                                text: "Локальное сохранение отметок недоступно."
                                color: Theme.warning
                                font.pixelSize: Theme.fontBody
                                font.family: Theme.fontFamily
                                wrapMode: Text.Wrap
                            }
                            Repeater {
                                model: [
                                    { title: "Краткая техника", body: root.details.brief || "" },
                                    { title: "Мышцы", body: root.details.muscles || "" },
                                    { title: "Оборудование", body: root.details.equipment || "" },
                                    { title: "Подготовка", body: root.details.preparation || "" },
                                    { title: "Выполнение", body: root.details.steps || "" },
                                    { title: "Дыхание", body: root.details.breathing || "" },
                                    { title: "Частые ошибки", body: root.details.errors || "" },
                                    { title: "Ограничения и условия", body: root.details.limitations || "" },
                                    { title: "Как записывать", body: root.details.counting || "" }
                                ]
                                SurfaceCard {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    ColumnLayout {
                                        anchors.fill: parent
                                        spacing: Theme.spaceSmall
                                        SectionHeader { Layout.fillWidth: true; title: modelData.title }
                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.body
                                            textFormat: Text.PlainText
                                            color: Theme.text
                                            font.pixelSize: Theme.fontBody
                                            font.family: Theme.fontFamily
                                            wrapMode: Text.Wrap
                                        }
                                    }
                                }
                            }
                            SectionHeader { Layout.fillWidth: true; title: "Другие варианты" }
                            Repeater {
                                model: root.details.alternatives || []
                                AppButton {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    text: modelData.title + (modelData.ready ? "" : " · готовится")
                                    enabled: modelData.ready
                                    tone: "secondary"
                                    onClicked: root.sport.selectExercise(modelData.identifier)
                                }
                            }
                            SectionHeader { Layout.fillWidth: true; title: "Источники" }
                            Repeater {
                                model: root.details.sources || []
                                ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    AppButton {
                                        Layout.fillWidth: true
                                        text: modelData.title
                                        tone: "secondary"
                                        onClicked: Qt.openUrlExternally(modelData.url)
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "Сверено: " + modelData.date
                                        color: Theme.secondaryText
                                        font.pixelSize: Theme.fontSmall
                                        font.family: Theme.fontFamily
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        SportResultsPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.sport.section === "history" || root.sport.section === "progress"
            sport: root.sport
            progress: root.sport.section === "progress"
        }
    }
}
